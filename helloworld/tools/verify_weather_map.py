"""Exercise the real GSP simulator map through its documented automation API.

Usage: python tools/verify_weather_map.py build-preview/map-live
Start sim.exe with API and application-backend channels before running this.
"""
import json
from pathlib import Path
import struct
import sys
import time

from PIL import Image

PROJECT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PROJECT / 'managed_components/espressif__esp-gsp/tools/sim_bridge'))
from rpc_client import connect


def main():
    folder = Path(sys.argv[1]).resolve()
    ready = json.loads((folder / 'sim-ready.json').read_text())
    port = int(ready['api'].rsplit(':', 1)[1])
    with connect(port=port) as api:
        def call(method, params=None):
            if method == 'tap':
                call('feed_pointer', {**params, 'pressed': True})
                time.sleep(0.12)
                call('feed_pointer', {**params, 'pressed': False})
                time.sleep(0.12)
                return
            result = api.call(method, params or {})
            if 'error' in result:
                raise RuntimeError(result)
            return result

        call('tap', {'x': 451, 'y': 449})
        time.sleep(0.6)
        call('wait', {'frames': 30})
        call('tap', {'x': 310, 'y': 35})
        time.sleep(0.4)
        # Weather opens the place keyboard directly. Switch Korean -> English.
        call('tap', {'x': 50, 'y': 442})
        keys = 'qwertyuiopasdfghjklzxcvbnm!?.,0123456789'
        for char in 'seoul':
            index = keys.index(char)
            call('tap', {'x': 37 + index % 10 * 45, 'y': 222 + index // 10 * 52})
        call('tap', {'x': 400, 'y': 442})
        time.sleep(3)
        call('screenshot', {'path': str(folder / 'weather-place-results.png'), 'format': 'png'})
        call('tap', {'x': 200, 'y': 274})
        time.sleep(0.4)
        shot = folder / 'weather-map-live.png'
        deadline = time.monotonic() + 50
        missing = 440 * 260
        displayed = False
        while time.monotonic() < deadline:
            call('screenshot', {'path': str(shot), 'format': 'png'})
            image = Image.open(shot).convert('RGB')
            region = image.crop((20, 104, 460, 364))
            # RGB565 checkerboard used only while a tile is missing.
            colors = region.getcolors(440*260) or []
            missing = sum(n for n,c in colors
                          if c in ((41,44,41),(33,32,33),(40,44,40),(32,32,32)))
            if len(colors)>100 and missing < 500 and list((folder / 'map-cache').glob('*.tile')):
                displayed = True
                break
            time.sleep(0.5)
        if not displayed:
            raise AssertionError(f'Map still contains {missing} unloaded pixels: {shot}')
        tiles = list((folder / 'map-cache').glob('*.tile'))
        assert tiles, 'No downloaded map tiles were persisted'
        before = (37.20036, 127.09558)
        try:
            before = struct.unpack_from('<dd', (folder / 'weather-location.bin').read_bytes(), 260)
        except FileNotFoundError:
            pass
        call('tap', {'x': 320, 'y': 200})
        deadline = time.monotonic() + 30
        saved = b''
        while time.monotonic() < deadline:
            try:
                saved = (folder / 'weather-location.bin').read_bytes()
            except FileNotFoundError:
                pass
            if len(saved) >= 276:
                selected = struct.unpack_from('<dd', saved, 260)
                name = saved[4:100].split(b'\0',1)[0].decode('utf-8')
                if (abs(selected[0]-before[0])>0.00001 or abs(selected[1]-before[1])>0.00001) and name!='지도 선택' and saved[196:260].split(b'\0',1)[0]:
                    break
            time.sleep(0.2)
        lat, lon = struct.unpack_from('<dd', saved, 260)
        assert abs(lat-before[0])>0.00001 or abs(lon-before[1])>0.00001
        name = saved[4:100].split(b'\0',1)[0].decode('utf-8')
        assert name!='지도 선택', 'Selected coordinate address was not resolved'
        assert saved[196:260].split(b'\0',1)[0], 'Selected coordinate forecast did not confirm its timezone'
        time.sleep(0.3)
        call('screenshot', {'path': str(folder / 'weather-map-selected.png'), 'format': 'png'})
        print(f'PASS: place search, map, address and forecast; {len(tiles)} cached tiles, selected {lat:.6f}, {lon:.6f}')
        print(ready.get('browser') or 'Headless simulator verified')


if __name__ == '__main__':
    main()
