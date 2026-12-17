"""同步图片格式转换与缩放示例（无需调用 init / initSet）。"""

from pathlib import Path
from sr_vulkan import sr_vulkan as sr

SCRIPT_DIR = Path(__file__).resolve().parent
INPUT_IMAGE = SCRIPT_DIR / "0.jpg"
OUTPUT_DIR = SCRIPT_DIR / "sr-tmp"


def main():
    data = INPUT_IMAGE.read_bytes()
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

    # 可选编码/解码参数（对 convert 与 add 均生效）
    sr.setWebpQuality(85)
    sr.setAutoTransform(True)

    # 1. 纯格式转换（width=0, height=0 保持原分辨率）
    for fmt in ("webp", "png", "jxl"):
        out_data = sr.convert(data, fmt)
        if not out_data:
            print(f"转换 {fmt} 失败：{sr.getLastError()}")
            continue
        out_path = OUTPUT_DIR / f"convert_orig.{fmt}"
        out_path.write_bytes(out_data)
        print(f"已保存：{out_path}（{len(data)} -> {len(out_data)} bytes）")

    # 2. 格式转换并指定输出分辨率（需同时传入 width > 0 且 height > 0 才会触发缩放）
    resized = sr.convert(data, "webp", width=160, height=120)
    if not resized:
        raise RuntimeError(f"缩放转换失败：{sr.getLastError()}")
    resized_path = OUTPUT_DIR / "convert_160x120.webp"
    resized_path.write_bytes(resized)
    print(f"已保存：{resized_path}（{len(resized)} bytes）")


if __name__ == "__main__":
    main()
