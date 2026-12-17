"""同步单任务超分示例（演示 init -> initSet -> add -> load2 -> stop 完整流程）。"""

from pathlib import Path
import time
from sr_vulkan import sr_vulkan as sr

SCRIPT_DIR = Path(__file__).resolve().parent
INPUT_IMAGE = SCRIPT_DIR / "0.jpg"
OUTPUT_DIR = SCRIPT_DIR / "sr-tmp"
LOCAL_MODELS_DIR = SCRIPT_DIR.parent / "models"


def main():
    data = INPUT_IMAGE.read_bytes()
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

    try:
        # 1. 初始化 ncnn / Vulkan
        sts = sr.init()
        gpu_infos = sr.getGpuInfo()
        cpu_cores = sr.getCpuCoreNum()
        gpu_cores = sr.getGpuCoreNum(0)
        print(f"init={sts}, version={sr.getVersion()}, gpuList={gpu_infos}, cpuCores={cpu_cores}, gpuCores={gpu_cores}")

        # 2. 设置模型路径（优先使用仓库根目录 models/，否则自动使用 pip 安装的模型包）
        if LOCAL_MODELS_DIR.is_dir():
            sr.setModelPath(str(LOCAL_MODELS_DIR))

        # 3. 可选参数配置（setThreadNum 必须在 initSet 之前调用）
        # sr.setDebug(True)
        sr.setWebpQuality(90)
        sr.setAutoTransform(True)
        # sr.setRealcuganSyncgap(1)  # 1(慢/质量最高) ~ 3(快)
        sr.setThreadNum(1, 1, 1)

        # 4. 选择计算设备（若无可用 Vulkan GPU 或为 LLVM 软渲染则自动回退 CPU 模式）
        use_cpu = sts < 0 or not gpu_infos or (len(gpu_infos) == 1 and "LLVM" in gpu_infos[0])
        sts = sr.initSet(-1, cpu_cores) if use_cpu else sr.initSet(0)
        if sts != 0:
            raise RuntimeError(f"initSet 失败({sts})：{sr.getLastError()}")
        print(f"已启用设备：{'CPU' if use_cpu else f'GPU 0 ({gpu_infos[0]})'}")

        # 5. 提交按倍率超分任务，并使用 load2() 获取结构化 dict 结果
        model_index = sr.MODEL_WAIFU2X_CUNET_UP2X_DENOISE3X
        task_id = sr.add(data, model_index, backId=1, scale=2.0)
        if task_id <= 0:
            raise RuntimeError(f"add 失败({task_id})：{sr.getLastError()}")

        res = sr.load2(0)
        if res is None:
            raise RuntimeError(f"load2 返回 None：{sr.getLastError()}")
        if not res["data"]:
            raise RuntimeError(f"超分任务失败(backId={res['backId']})：{res['error']}")

        out_path = OUTPUT_DIR / f"sync_{res['backId']}.{res['format']}"
        out_path.write_bytes(res["data"])
        print(
            f"已保存：{out_path} | "
            f"{res['inFormat']} {res['inWidth']}x{res['inHeight']} -> "
            f"{res['format']} {res['outWidth']}x{res['outHeight']} | "
            f"model={sr.getModelName(res['modelIndex'])}({res['modelIndex']}) | "
            f"animated={res['isAnimated']} | "
            f"tick={res['tick']:.3f}s "
            f"(decode={res['decodeTick']:.3f}s, proc={res['procTick']:.3f}s, encode={res['encodeTick']:.3f}s)"
        )

        # 6. 可选：按固定目标宽高输出（同时可指定 format 与 tileSize 降低显存/内存占用）
        # task_id2 = sr.add(data, model_index, backId=2, width=500, height=360, format="webp", tileSize=200)
        # if task_id2 > 0:
        #     # 旧版 load(0) 返回四元组 (data, format, backId, tick)
        #     info = sr.load(0)
        #     if info and info[0]:
        #         new_data, fmt, back_id, tick = info
        #         (OUTPUT_DIR / f"sync_{back_id}.{fmt}").write_bytes(new_data)
    finally:
        # stop() 为异步回收线程与 Vulkan 资源，留出短暂退出时间
        sr.stop()
        time.sleep(1)


if __name__ == "__main__":
    main()
