"""Rasterize Noto Sans KR Regular into the packed bitmap read by coco_keyboard.c."""

from pathlib import Path
import argparse

from PIL import Image, ImageDraw, ImageFont


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("font", type=Path, help="Path to NotoSansKR-Regular.otf")
    parser.add_argument("--large", action="store_true", help="Build the 24px settings/History font, including ASCII")
    args = parser.parse_args()

    size = 24 if args.large else 16
    font = ImageFont.truetype(args.font, size)
    output = Path(__file__).resolve().parents[1] / "main" / ("coco_large.bin" if args.large else "coco_hangul.bin")
    ranges = ((0x20, 0x7e), (0x3131, 0x3163), (0xAC00, 0xD7A3)) if args.large else ((0x3131, 0x3163), (0xAC00, 0xD7A3))
    with output.open("wb") as bitmap:
        for first, last in ranges:
            for codepoint in range(first, last + 1):
                image = Image.new("L", (size, size))
                ImageDraw.Draw(image).text((0, 21 if args.large else 14), chr(codepoint), font=font, anchor="ls", fill=255)
                bitmap.write(image.point(lambda opacity: 255 if opacity >= 96 else 0).convert("1").tobytes())


if __name__ == "__main__":
    main()
