"""Rasterize Noto Sans KR Regular into the packed bitmap read by coco_keyboard.c."""

from pathlib import Path
import argparse

from PIL import Image, ImageDraw, ImageFont


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("font", type=Path, help="Path to NotoSansKR-Regular.otf")
    args = parser.parse_args()

    font = ImageFont.truetype(args.font, 16)
    output = Path(__file__).resolve().parents[1] / "main" / "coco_hangul.bin"
    with output.open("wb") as bitmap:
        for first, last in ((0x3131, 0x3163), (0xAC00, 0xD7A3)):
            for codepoint in range(first, last + 1):
                image = Image.new("L", (16, 16))
                ImageDraw.Draw(image).text((0, 14), chr(codepoint), font=font, anchor="ls", fill=255)
                bitmap.write(image.point(lambda opacity: 255 if opacity >= 96 else 0).convert("1").tobytes())


if __name__ == "__main__":
    main()
