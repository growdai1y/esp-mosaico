"""Encode five-second GIFs from production-renderer animation frames."""
from pathlib import Path
import argparse
from PIL import Image, ImageChops, ImageStat


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("frames", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    for name in ("day", "night"):
        paths = sorted(args.frames.glob(f"{name}-*.ppm"))
        if len(paths) != 100:
            raise ValueError(f"Expected 100 {name} frames, got {len(paths)}")
        frames = []
        for path in paths:
            with Image.open(path) as source:
                frames.append(source.convert("RGB").quantize(colors=128, dither=Image.Dither.NONE))
        output = args.output / f"mosaico-{name}.gif"
        frames[0].save(output, save_all=True, append_images=frames[1:],
                       duration=50, loop=0, optimize=True, disposal=1)
        with Image.open(output) as gif:
            duration = 0
            changed = 0
            previous = None
            for i in range(gif.n_frames):
                gif.seek(i)
                current = gif.convert("RGB")
                duration += gif.info["duration"]
                if previous is not None and ImageChops.difference(previous, current).getbbox():
                    changed += 1
                previous = current.copy()
            if duration != 5000 or changed < 80 or gif.size != (480, 480):
                raise ValueError(f"Invalid animation: {duration=} {changed=} {gif.size=}")
            gif.seek(0)
            brightness = sum(ImageStat.Stat(gif.convert("RGB")).mean) / 3
            print(f"{output}: {gif.n_frames} frames, {duration} ms, {changed} changes, "
                  f"brightness {brightness:.1f}, {output.stat().st_size} bytes")


if __name__ == "__main__":
    main()
