#!/usr/bin/env python3
"""Convert an image file (PNG/JPG/JPEG/BMP/WEBP) into src/img.cpp byte array
for embedding as the built-in fallback wallpaper in WindowInjection.dll.

Usage:
    python tools/img2cpp.py assets/default_privacy_bg.png --raw -o src/img.cpp
    python tools/img2cpp.py my_photo.png --max-width 2560 --quality 90 -o src/img.cpp
    python tools/img2cpp.py my_image.png --raw -o src/img.cpp
"""

import argparse
import io
import os
import sys


def load_image_bytes(input_path: str, raw: bool, max_width: int, quality: int) -> bytes:
    if raw:
        with open(input_path, "rb") as f:
            return f.read()

    try:
        from PIL import Image
    except ImportError:
        print(
            "[info] Pillow is not installed; embedding original file bytes directly (--raw mode).",
            file=sys.stderr,
        )
        with open(input_path, "rb") as f:
            return f.read()

    im = Image.open(input_path).convert("RGB")
    if max_width > 0 and im.width > max_width:
        new_h = max(1, round(im.height * (max_width / im.width)))
        im = im.resize((max_width, new_h), Image.Resampling.LANCZOS)

    buf = io.BytesIO()
    im.save(buf, format="JPEG", quality=quality, subsampling=0, optimize=True)
    return buf.getvalue()


def write_img_cpp(data: bytes, output_path: str) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(output_path)), exist_ok=True)
    with open(output_path, "w", encoding="utf-8", newline="\n") as f:
        f.write('#include "pch.h"\n')
        f.write('#include "./img.h"\n\n')
        f.write("const unsigned char g_img[] = {\n")
        for i in range(0, len(data), 16):
            chunk = data[i : i + 16]
            line = ", ".join(f"0x{b:02x}" for b in chunk)
            f.write(f"    {line},\n")
        f.write("};\n\n")
        f.write(f"const long long g_imgLen = {len(data)}LL;\n")


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate src/img.cpp from an image file.")
    parser.add_argument("input", help="Path to source image (PNG/JPG/BMP/WEBP)")
    parser.add_argument("-o", "--output", default="src/img.cpp", help="Output C++ file (default: src/img.cpp)")
    parser.add_argument("--raw", action="store_true", help="Embed raw file bytes without JPEG re-encoding")
    parser.add_argument("--max-width", type=int, default=2560, help="Max width when re-encoding (default: 2560, 0=unlimited)")
    parser.add_argument("--quality", type=int, default=90, help="JPEG quality when re-encoding (default: 90)")
    args = parser.parse_args()

    if not os.path.isfile(args.input):
        print(f"Error: input file not found: {args.input}", file=sys.stderr)
        return 1

    data = load_image_bytes(args.input, args.raw, args.max_width, args.quality)
    write_img_cpp(data, args.output)
    print(f"Generated {args.output} ({len(data):,} embedded bytes from {args.input})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
