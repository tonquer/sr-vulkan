"""自定义 RealESRGAN 兼容模型注册与超分示例。

演示如何使用 registerModel() 动态注册第三方 ncnn 超分模型（如 APISR、Nomos8k SPAN 等），
并展示标准模式（modelIndex）、TTA 模式（modelIndex + 1）与 load2() 结构化结果。

注意：
- 自定义模型基于 RealESRGAN 引擎，仅支持 Vulkan GPU（不支持 CPU 模式 gpuId=-1）。
- 模型目录下需同时存在 <modelName>.param 和 <modelName>.bin 文件。
"""

import argparse
from pathlib import Path
import time
from sr_vulkan import sr_vulkan as sr

SCRIPT_DIR = Path(__file__).resolve().parent
INPUT_IMAGE = SCRIPT_DIR / "0.jpg"
OUTPUT_DIR = SCRIPT_DIR / "sr-tmp"
LOCAL_MODELS_DIR = SCRIPT_DIR.parent / "models"

# 常见自定义模型候选列表：(modelDir, modelName, scale, prepadding)
DEFAULT_CUSTOM_CANDIDATES = [
    ("apisr", "APISR_X4RRDB_UP2X", 2, 10),
    ("apisr", "APISR_X4RRDB_UP4X", 4, 10),
    ("nomos8k", "4xNomos8k_span_otf_weak_fp16", 4, 10),
    ("nomos8k", "4xNomos8k_span_otf_medium_fp16", 4, 10),
    ("nomos8k", "4xNomos8k_span_otf_strong_fp16", 4, 10),
]


def detect_custom_models(models_root: Path):
    """自动扫描 models_root 下可用的候选自定义模型。"""
    found = []
    for model_dir, model_name, scale, prepadding in DEFAULT_CUSTOM_CANDIDATES:
        base = models_root / model_dir / model_name
        if base.with_suffix(".param").is_file() and base.with_suffix(".bin").is_file():
            found.append((model_dir, model_name, scale, prepadding))
    return found


def parse_args():
    parser = argparse.ArgumentParser(description="sr_vulkan 自定义模型注册与超分示例")
    parser.add_argument("--models-root", type=str, default=str(LOCAL_MODELS_DIR), help="模型根目录（传给 setModelPath）")
    parser.add_argument("--model-dir", type=str, default="", help="自定义模型目录（相对 models-root 的子目录或绝对路径）")
    parser.add_argument("--model-name", type=str, default="", help="自定义模型文件名（不含 .param/.bin 后缀）")
    parser.add_argument("--scale", type=int, default=4, choices=[1, 2, 3, 4], help="模型原生放大倍率（1/2/3/4）")
    parser.add_argument("--prepadding", type=int, default=10, help="边缘填充像素（>= 0，默认 10）")
    parser.add_argument("--tta", action="store_true", help="启用 TTA 模式（使用 modelIndex + 1）")
    parser.add_argument("--format", type=str, default="png", help="输出格式（默认 png）")
    parser.add_argument("--gpu", type=int, default=0, help="Vulkan GPU 索引（默认 0）")
    parser.add_argument("--input", type=str, default=str(INPUT_IMAGE), help="输入图片路径")
    return parser.parse_args()


def main():
    args = parse_args()
    models_root = Path(args.models_root).resolve()
    input_path = Path(args.input).resolve()
    data = input_path.read_bytes()
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

    # 确定要运行的自定义模型列表
    if args.model_name:
        custom_specs = [(args.model_dir, args.model_name, args.scale, args.prepadding)]
    else:
        custom_specs = detect_custom_models(models_root)
        if not custom_specs:
            raise FileNotFoundError(
                f"未在 {models_root} 下找到内置候选自定义模型，"
                "请通过 --model-dir / --model-name / --scale 手动指定 .param/.bin 模型。"
            )
        # 默认演示前两个已检测到的自定义模型，如需全部运行可自行去掉切片
        custom_specs = custom_specs[:2]

    try:
        status = sr.init()
        gpu_infos = sr.getGpuInfo()
        if status < 0 or not gpu_infos:
            raise RuntimeError(f"自定义模型需要 Vulkan GPU 支持，当前未检测到可用 GPU：{gpu_infos}")

        if models_root.is_dir():
            sr.setModelPath(str(models_root))
        sr.setThreadNum(1, 1, 1)
        sr.setAutoTransform(True)

        status = sr.initSet(args.gpu)
        if status != 0:
            raise RuntimeError(f"initSet(gpuId={args.gpu}) 失败({status})：{sr.getLastError()}")
        print(f"已启用 GPU {args.gpu}: {gpu_infos[args.gpu]}")

        for idx, (model_dir, model_name, scale, prepadding) in enumerate(custom_specs, 1):
            # 1. 注册自定义模型（返回偶数 modelIndex；TTA 模式对应 modelIndex + 1）
            model_index = sr.registerModel(
                modelName=model_name,
                modelDir=model_dir,
                scale=scale,
                prepadding=prepadding,
            )
            if model_index < 0:
                raise RuntimeError(f"registerModel 失败：{sr.getLastError()}")

            # 验证重复注册同一 (modelName, modelDir) 会复用原有索引
            same_index = sr.registerModel(model_name, model_dir, scale, prepadding)
            assert same_index == model_index

            use_index = model_index + 1 if args.tta else model_index
            resolved_name = sr.getModelName(use_index)
            print(
                f"\n[{idx}] 注册成功：modelName={resolved_name}, modelDir={model_dir!r}, "
                f"scale={scale}x, index={model_index}, 使用索引={use_index} ({'TTA' if args.tta else '标准'})"
            )

            # 2. 提交超分任务并用 load2() 获取完整结果字典
            task_id = sr.add(data, use_index, backId=idx, scale=float(scale), format=args.format)
            if task_id <= 0:
                raise RuntimeError(f"add 失败({task_id})：{sr.getLastError()}")

            res = sr.load2(0)
            if res is None:
                raise RuntimeError(f"load2 返回 None：{sr.getLastError()}")
            if not res["data"]:
                raise RuntimeError(f"自定义模型推理失败(backId={res['backId']})：{res['error']}")

            suffix = "_tta" if args.tta else ""
            out_path = OUTPUT_DIR / f"custom_{model_name}{suffix}.{res['format']}"
            out_path.write_bytes(res["data"])
            print(
                f"    已保存：{out_path}\n"
                f"    分辨率：{res['inFormat']} {res['inWidth']}x{res['inHeight']} -> "
                f"{res['format']} {res['outWidth']}x{res['outHeight']} | "
                f"modelIndex={res['modelIndex']} | animated={res['isAnimated']}\n"
                f"    耗时：{res['tick']:.3f}s "
                f"(decode={res['decodeTick']:.3f}s, proc={res['procTick']:.3f}s, encode={res['encodeTick']:.3f}s)"
            )
    finally:
        sr.stop()
        time.sleep(1)


if __name__ == "__main__":
    main()
