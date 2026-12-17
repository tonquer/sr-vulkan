"""全模型超分耗时基准测试示例。"""

import argparse
import math
from pathlib import Path
import queue
import threading
import time
from sr_vulkan import sr_vulkan as sr
from sr_vulkan import enum

SCRIPT_DIR = Path(__file__).resolve().parent
INPUT_IMAGE = SCRIPT_DIR / "0.jpg"
OUTPUT_DIR = SCRIPT_DIR / "sr-tmp"
LOCAL_MODELS_DIR = SCRIPT_DIR.parent / "models"
BASE_MODEL_NAME = "MODEL_WAIFU2X_CUNET_UP2X_DENOISE3X"


def receive_images(tasks, result_queue, task_names, output_dir, save_output, errors):
    """读取每个完成任务的结果并记录各阶段耗时。"""
    try:
        while tasks.get() is not None:
            res = sr.load2(0)
            if res is None:
                break
            back_id = res["backId"]
            if not res["data"]:
                print(f"超分失败：backId={back_id}, error={res['error']}", flush=True)
                result_queue.put((back_id, None, res["error"]))
                continue

            if save_output:
                name = task_names.get(back_id, f"task_{back_id}")
                out_path = output_dir / f"{name}.{res['format']}"
                out_path.write_bytes(res["data"])
                saved_info = f"已保存：{out_path} | "
            else:
                saved_info = ""

            result_queue.put((back_id, res, ""))
            print(
                f"{saved_info}{res['inWidth']}x{res['inHeight']} -> {res['outWidth']}x{res['outHeight']} | "
                f"总耗时：{res['tick']:.3f}s "
                f"(decode={res['decodeTick']:.3f}s, proc={res['procTick']:.3f}s, encode={res['encodeTick']:.3f}s)",
                flush=True,
            )
    except Exception as error:
        errors.append(error)


def parse_args():
    parser = argparse.ArgumentParser(description="sr_vulkan 模型耗时基准测试")
    parser.add_argument("--models", type=str, default="", help="自定义模型根目录（默认自动检测 ../models）")
    parser.add_argument("--gpu", type=int, default=0, help="指定 GPU 索引（默认 0）")
    parser.add_argument("--cpu", action="store_true", help="强制使用 CPU 模式")
    parser.add_argument("--no-tta", action="store_true", help="跳过 _TTA 模型以加快测试")
    parser.add_argument("--limit", type=int, default=0, help="仅测试前 N 个模型（0 表示全部）")
    parser.add_argument("--no-save", action="store_true", help="不落盘保存输出图片")
    return parser.parse_args()


def main():
    args = parse_args()
    tasks = queue.Queue()
    result_queue = queue.Queue()
    task_names = {}
    model_name_by_id = {}
    errors = []
    receivers = []
    pending_count = 0

    data = INPUT_IMAGE.read_bytes()
    if not args.no_save:
        OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

    model_names = list(enum.AllModelNames)
    if args.no_tta:
        model_names = [m for m in model_names if not m.endswith("_TTA")]
    if args.limit > 0:
        model_names = model_names[: args.limit]

    try:
        status = sr.init()
        gpu_infos = sr.getGpuInfo()
        model_path = Path(args.models) if args.models else LOCAL_MODELS_DIR
        if model_path.is_dir():
            sr.setModelPath(str(model_path))

        sr.setThreadNum(1, 1, 1)
        sr.setAutoTransform(True)
        # sr.setDebug(True)

        use_cpu = args.cpu or status < 0 or not gpu_infos or (len(gpu_infos) == 1 and "LLVM" in gpu_infos[0])
        status = sr.initSet(-1, sr.getCpuCoreNum()) if use_cpu else sr.initSet(args.gpu)
        if status != 0:
            raise RuntimeError(f"初始化失败({status})：{sr.getLastError()}")
        print(f"设备：{'CPU' if use_cpu else f'GPU {args.gpu}'}，GPU列表：{gpu_infos}，待测模型数：{len(model_names)}", flush=True)

        thread_num = 1
        for i in range(thread_num):
            receiver = threading.Thread(
                target=receive_images,
                args=(tasks, result_queue, task_names, OUTPUT_DIR, not args.no_save, errors),
                name=f"sr-result-loader-{i}",
            )
            receiver.start()
            receivers.append(receiver)

        for back_id, model_name in enumerate(model_names, 1):
            model_index = getattr(sr, model_name)
            model_name_by_id[back_id] = model_name
            task_names[back_id] = f"tmp_{model_name}_{back_id}"
            task_id = sr.add(data, model_index, back_id, scale=2.0)
            if task_id <= 0:
                raise RuntimeError(f"提交任务 {back_id} ({model_name}) 失败：{sr.getLastError()}")
            tasks.put(back_id)
            pending_count += 1
            print(f"已提交：taskId={task_id}，backId={back_id}，model={model_name}", flush=True)
    finally:
        succeeded = []
        failed = []
        base_cost = 0.0

        while pending_count > 0:
            back_id, res, err = result_queue.get()
            model_name = model_name_by_id.get(back_id, str(back_id))
            if res is None:
                failed.append((model_name, err))
            else:
                tick = res["tick"]
                succeeded.append((model_name, tick, res["procTick"]))
                if model_name == BASE_MODEL_NAME:
                    base_cost = max(0.0001, tick)
            pending_count -= 1

        for _ in receivers:
            tasks.put(None)

        if succeeded:
            succeeded.sort(key=lambda item: item[1])
            if base_cost <= 0:
                base_cost = max(0.0001, succeeded[0][1])
            print("\n=== 耗时排名 ===", flush=True)
            for rank, (model_name, tick, proc_tick) in enumerate(succeeded, 1):
                rate = math.trunc(tick / base_cost * 100)
                print(
                    f"排名：{rank:2d}，模型：{model_name}，基准：{rate:4d}%，总耗时：{tick:.3f}s（推理：{proc_tick:.3f}s）",
                    flush=True,
                )

        if failed:
            print("\n=== 失败模型 ===", flush=True)
            for model_name, err in failed:
                print(f"模型：{model_name}，错误：{err}", flush=True)

        sr.stop()
        for receiver in receivers:
            receiver.join(timeout=5)
        if errors:
            for err in errors:
                print(f"接收线程异常：{err}", flush=True)
        time.sleep(1)
        print("end")


if __name__ == "__main__":
    main()
