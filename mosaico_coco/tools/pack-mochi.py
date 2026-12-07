"""Pack cropped Mochi GIF frames as compressed indexed color for the LCD."""

import json
import struct
from pathlib import Path
from zlib import compress

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "artifacts" / "mochi"
CROP = (68, 60, 252, 180)


def pack_frame(image):
    indexed = image.convert("RGB").crop(CROP).quantize(colors=32, dither=Image.Dither.NONE)
    palette = indexed.getpalette()
    frame = bytearray()
    for r, g, b in zip(palette[0:96:3], palette[1:96:3], palette[2:96:3]):
        frame.extend(struct.pack("<H", (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)))
    frame.extend(bytes(64 - len(frame)))
    frame.extend(compress(indexed.tobytes(), level=9))
    return frame


def main():
    manifest = json.loads((SOURCE / "manifest.json").read_text(encoding="utf-8"))
    index = bytearray()
    frames = bytearray()
    for clip in manifest:
        name = clip["id"].encode("ascii")
        if len(name) >= 16:
            raise ValueError(f"Expression ID is too long: {clip['id']}")
        with Image.open(SOURCE / clip["file"]) as image:
            index.extend(struct.pack("<16sIHBB", name, len(frames), image.n_frames,
                                     clip["mode"] == "loop", 0))
            for i in range(image.n_frames):
                image.seek(i)
                frame = pack_frame(image)
                frames.extend(struct.pack("<HI", image.info.get("duration", 100) or 100, len(frame)))
                frames.extend(frame)
    width, height = CROP[2] - CROP[0], CROP[3] - CROP[1]
    header = struct.pack("<4sHHH", b"MCHI", width, height, len(manifest))
    (ROOT / "main" / "mochi_frames.bin").write_bytes(header + index + frames)


if __name__ == "__main__":
    main()
