"""Portable C lifecycle tests and optional every-frame source fidelity check."""
import argparse
import json
from pathlib import Path
import re
import struct
import subprocess
import time

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('--cc', required=True)
parser.add_argument('--source', type=Path)
args = parser.parse_args()
build = root / 'tests' / '_build'
build.mkdir(exist_ok=True)
exe = build / 'face_model.exe'
subprocess.run([args.cc,'-std=c11','-Wall','-Wextra','-Werror','-DFACE_ASSETS_HOST','-I',str(root),str(root/'tests/test_face.c'),str(root/'face_model.c'),str(root/'assets/face_assets.c'),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
render_exe = build / 'face_render.exe'
subprocess.run([args.cc,'-std=c11','-O2','-Wall','-Wextra','-Werror','-DFACE_ASSETS_HOST','-I',str(root),str(root/'tests/test_render.c'),str(root/'face_render.c'),str(root/'assets/face_assets.c'),'-o',str(render_exe)],check=True)
subprocess.run([str(render_exe),str(root/'assets/mochi_pixels.bin')],check=True)

status_exe = build / 'face_status.exe'
subprocess.run([args.cc,'-std=c11','-Wall','-Wextra','-Werror','-I',str(root),str(root/'tests/test_status.c'),str(root/'face_status.c'),'-o',str(status_exe)],check=True)
subprocess.run([str(status_exe)],check=True)

main_exe = build / 'face_main.exe'
subprocess.run([args.cc,'-std=c11','-Wall','-Wextra','-Werror','-I',str(root/'tests/main_stubs'),str(root/'tests/test_main.c'),'-o',str(main_exe)],check=True)
subprocess.run([str(main_exe)],check=True)

settings_exe = build / 'face_settings.exe'
subprocess.run([args.cc,'-std=c11','-Wall','-Wextra','-Werror','-I',str(root),str(root/'tests/test_settings.c'),str(root/'face_settings.c'),'-o',str(settings_exe)],check=True)
subprocess.run([str(settings_exe)],check=True)

ui_exe = build / f'face_ui_{time.time_ns()}.exe'
subprocess.run([args.cc,'-std=c11','-Wall','-Wextra','-Werror','-DFACE_ASSETS_HOST','-I',str(root/'include'),'-I',str(root/'tests/face_stubs'),'-I',str(root),str(root/'tests/test_face_ui.c'),str(root/'face_settings.c'),str(root/'face_status.c'),str(root/'face_model.c'),str(root/'face_render.c'),str(root/'assets/face_assets.c'),'-o',str(ui_exe)],check=True)
subprocess.run([str(ui_exe)],check=True)

if args.source:
    from PIL import Image, ImageSequence
    code = (root/'assets/face_assets.c').read_text()
    rows = [list(map(int,x.split(','))) for x in re.findall(r'rows_\d+\[241\] = \{([^}]+)\}',code)]
    stream = (root/'assets/mochi_pixels.bin').read_bytes()
    manifest = json.loads((args.source/'manifest.json').read_text(encoding='utf-8'))
    frame_index = 0
    row_cache = {}
    for asset in manifest:
        for frame in ImageSequence.Iterator(Image.open(args.source/asset['file'])):
            rgb = frame.convert('RGB').tobytes()
            expected = [((rgb[i]>>3)<<11)|((rgb[i+1]>>2)<<5)|(rgb[i+2]>>3) for i in range(0,len(rgb),3)]
            for y,offset in enumerate(rows[frame_index][:240]):
                if offset not in row_cache:
                    pixels=[]
                    at=offset
                    while len(pixels)<320:
                        assert at+4 <= len(stream), 'RLE read outside stream'
                        color,count=struct.unpack_from('<HH',stream,at)
                        assert count > 0
                        pixels.extend([color]*count)
                        at+=4
                    assert len(pixels)==320
                    row_cache[offset]=pixels
                assert row_cache[offset]==expected[y*320:(y+1)*320], f'{asset["id"]} frame {frame_index} row {y}'
            frame_index+=1
    assert frame_index==len(rows)
    print(f'All {frame_index} original GIF frames match RGB565 row stream: PASS')
