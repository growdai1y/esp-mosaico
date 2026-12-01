"""Generate the GSP canvas and compact glyph data shared by both targets."""
import json
from pathlib import Path
import sys

from PIL import Image, ImageDraw, ImageFont


def render(folder):
    messages = json.loads((folder/'water.json').read_text(encoding='utf-8'))['messages']
    scene_path = folder/'main.json'
    scene = json.loads(scene_path.read_text(encoding='utf-8'))
    scene['swipe'] = False
    scene['objects'] = [dict(type='image', name='water_surface', x=0, y=0,
                             w=480, h=480, image='canvas.png', codec='rle16',
                             bind='water_surface')]
    Image.new('RGB', (480,480), messages[0]['background']).save(folder/'canvas.png')
    scene_path.write_text(json.dumps(scene, ensure_ascii=False), encoding='utf-8')
    defaults = [json.dumps(item['text'], ensure_ascii=False) for item in messages]
    (folder/'water_text_defaults.h').write_text(
        '#pragma once\nstatic const char *const water_text_defaults[]={'+','.join(defaults)+'};\n',
        encoding='utf-8')

    font = ImageFont.truetype(str(folder/'fonts/NotoSansKR-Regular.otf'), 24)
    atlas = bytearray()
    codepoints = list(range(32,127)) + list(range(0x3131,0x3164)) + list(range(0xac00,0xd7a4)) + [0x2103]
    # 24×28 fixed cells, four pixels per byte, followed by a one-byte advance.
    for cp in codepoints:
        char = chr(cp)
        tile = Image.new('L', (24,28))
        ImageDraw.Draw(tile).text((0,22), char, anchor='ls', font=font, fill=255)
        pixels = tile.tobytes()
        atlas.extend((pixels[i]>>6)|((pixels[i+1]>>6)<<2)|((pixels[i+2]>>6)<<4)|((pixels[i+3]>>6)<<6)
                     for i in range(0,len(pixels),4))
        atlas.append(max(1, min(24, round(font.getlength(char)))))
    (folder/'water_glyphs.bin').write_bytes(atlas)


if __name__ == '__main__':
    render(Path(sys.argv[1]))
