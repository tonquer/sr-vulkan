"""多线程异步批量超分示例（演示并发提交与后台线程接收 load2 结果）。"""

from pathlib import Path
import queue
import threading
import time
from sr_vulkan import sr_vulkan as sr

SCRIPT_DIR = Path(__file__).resolve().parent
INPUT_IMAGE = SCRIPT_DIR / "0.jpg"
OUTPUT_DIR = SCRIPT_DIR / "sr-tmp"
LOCAL_MODELS_DIR = SCRIPT_DIR.parent / "models"


def receive_images(tasks, done_queue, task_names, output_dir, errors):
    """每收到一个任务信号就从 sr_vulkan 取出一条完成结果。"""
    try:
        while tasks.get() is not None:
            res = sr.load2(0)
            if res is None:
                break
            back_id = res["backId"]
            if not res["data"]:
                print(f"超分失败：backId={back_id}, error={res['error']}", flush=True)
                done_queue.put(back_id)
                continue

            name = task_names.get(back_id, f"task_{back_id}")
            out_path = output_dir / f"{name}.{res['format']}"
            out_path.write_bytes(res["data"])
            done_queue.put(back_id)
            print(
                f"已保存：{out_path} | "
                f"{res['inFormat']} {res['inWidth']}x{res['inHeight']} -> "
                f"{res['format']} {res['outWidth']}x{res['outHeight']} | "
                f"耗时：{res['tick']:.3f}s "
                f"(decode={res['decodeTick']:.3f}s, proc={res['procTick']:.3f}s, encode={res['encodeTick']:.3f}s)",
                flush=True,
            )
    except Exception as error:
        errors.append(error)


def main():
    tasks = queue.Queue()
    done_queue = queue.Queue()
    task_names = {}
    errors = []
    receivers = []
    pending_count = 0

    data = INPUT_IMAGE.read_bytes()
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

    try:
        status = sr.init()
        gpu_infos = sr.getGpuInfo()
        if LOCAL_MODELS_DIR.is_dir():
            sr.setModelPath(str(LOCAL_MODELS_DIR))

        sr.setThreadNum(2, 2, 2)
        sr.setAutoTransform(True)
        # sr.setDebug(True)

        use_cpu = status < 0 or not gpu_infos or (len(gpu_infos) == 1 and "LLVM" in gpu_infos[0])
        status = sr.initSet(-1, sr.getCpuCoreNum()) if use_cpu else sr.initSet(0)
        if status != 0:
            raise RuntimeError(f"初始化失败({status})：{sr.getLastError()}")
        print(f"设备：{'CPU' if use_cpu else 'GPU 0'}，GPU列表：{gpu_infos}", flush=True)

        thread_num = 2
        for i in range(thread_num):
            receiver = threading.Thread(
                target=receive_images,
                args=(tasks, done_queue, task_names, OUTPUT_DIR, errors),
                name=f"sr-result-loader-{i}",
            )
            receiver.start()
            receivers.append(receiver)

        jobs = [
            ("MODEL_WAIFU2X_CUNET_UP2X_DENOISE3X", ""),
            ("MODEL_WAIFU2X_ANIME_UP2X_DENOISE3X", "webp"),
            ("MODEL_REALCUGAN_PRO_UP2X_DENOISE3X", "jxl"),
        ]
        for back_id, (model_name, fmt) in enumerate(jobs, 1):
            model_index = getattr(sr, model_name)
            task_names[back_id] = f"tmp_{model_name}_{back_id}"
            task_id = sr.add(data, model_index, back_id, scale=2.0, format=fmt)
            if task_id <= 0:
                raise RuntimeError(f"提交任务 {back_id} 失败：{sr.getLastError()}")
            tasks.put(back_id)
            pending_count += 1
            print(f"已提交：taskId={task_id}，backId={back_id}，model={model_name}", flush=True)
    finally:
        while pending_count > 0:
            done_queue.get()
            pending_count -= 1

        for _ in receivers:
            tasks.put(None)

        sr.stop()
        for receiver in receivers:
            receiver.join(timeout=5)
        if errors:
            for err in errors:
                print(f"接收线程异常：{err}", flush=True)
        # stop() 为异步关闭，留出退出宽限时间
        time.sleep(1)


if __name__ == "__main__":
    main()
