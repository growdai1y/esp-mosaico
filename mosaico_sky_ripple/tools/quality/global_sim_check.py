#!/usr/bin/env python3
"""Exercise the shared native UI against live city search via simulator RPC."""
import argparse
import json
from pathlib import Path
import socket
import subprocess
import sys
import time

app = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(app / 'managed_components/espressif__esp-gsp/tools/sim_bridge'))
from rpc_client import Peer


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--sim', required=True)
    args = parser.parse_args()
    manifest = json.loads((app / 'build-sim/water_backend-Release.json').read_text())
    out = app / '.codex-runs/global-ui'
    out.mkdir(parents=True, exist_ok=True)
    ready = out / f'ready-{time.time_ns()}.json'
    with socket.socket() as reserve:
        reserve.bind(('127.0.0.1', 0))
        port = reserve.getsockname()[1]
    log = (out / 'sim.log').open('wb')
    sim = subprocess.Popen([args.sim, '--bundle', manifest['bundle'], '--frames', '0',
        '--headless', '--backend-enable', '--backend-required', '--api-listen', f'tcp://127.0.0.1:{port}',
        '--input-mode', 'api-exclusive', '--ready-file', str(ready)], stdout=log, stderr=log)
    backend = None
    connection = None
    try:
        for _ in range(200):
            if ready.exists():
                info = json.loads(ready.read_text())
                if info.get('pid') != sim.pid:
                    raise RuntimeError('Unexpected simulator identity')
                break
            if sim.poll() is not None:
                raise RuntimeError('Simulator exited before ready')
            time.sleep(0.05)
        else:
            raise TimeoutError('Simulator readiness timeout')
        backend = subprocess.Popen([manifest['executable'], '--endpoint', info['backend'], '--duration-ms', '45000'], stdout=log, stderr=log)
        connection = socket.create_connection(('127.0.0.1', port), timeout=8)
        connection.settimeout(None)
        peer = Peer(connection.makefile('rb'), connection.makefile('wb'))

        def call(method, params=None):
            reply = peer.call(method, params)
            if 'error' in reply:
                raise RuntimeError(reply)
            return reply

        def tap(x, y):
            # A complete API tap can be coalesced before the C backend polls.
            # Hold each pointer state across multiple native render frames.
            call('feed_pointer', {'x': x, 'y': y, 'pressed': True})
            time.sleep(0.08)
            call('feed_pointer', {'x': x, 'y': y, 'pressed': False})
            time.sleep(0.08)

        def capture(name):
            call('screenshot', {'path': str(out / f'{name}.png'), 'format': 'png'})

        rows = ['qwertyuiop', 'asdfghjkl', 'zxcvbnm']

        def type_keys(keys):
            for key in keys:
                if key == ' ':
                    tap(190, 420)
                    continue
                row = next(r for r, letters in enumerate(rows) if key in letters)
                tap(16 + 22 * (10 - len(rows[row])) + 45 * rows[row].index(key) + 20, 228 + row * 62)

        time.sleep(1)
        capture('home-seoul')
        tap(350, 30)
        type_keys('new york')
        capture('search-new-york')
        tap(390, 420)
        time.sleep(5)
        capture('results-new-york')
        tap(380, 420)
        capture('results-new-york-page2')
        tap(80, 420)
        tap(48, 42)
        capture('edit-preserved-new-york')
        tap(390, 420)
        time.sleep(3)
        tap(100, 210)
        time.sleep(0.7)
        capture('home-new-york')
        tap(350, 30)
        tap(40, 420)
        type_keys('tjdnftl')
        capture('search-seoul-korean')
        tap(390, 420)
        time.sleep(5)
        capture('results-seoul-korean')
        tap(100, 210)
        time.sleep(0.7)
        capture('home-seoul-selected')
        tap(350, 30)
        tap(40, 420)
        type_keys('ghktjdtl')
        capture('search-hwaseong-korean')
        tap(390, 420)
        time.sleep(5)
        capture('results-hwaseong-korean')
        tap(100, 210)
        time.sleep(0.7)
        capture('home-hwaseong')
        call('feed_pointer', {'x': 350, 'y': 380, 'pressed': True})
        time.sleep(1.2)
        call('feed_pointer', {'x': 350, 'y': 380, 'pressed': False})
        time.sleep(0.2)
        capture('weather-settings')
        tap(48, 32)
        backend.wait(timeout=50)
        if backend.returncode:
            raise RuntimeError(f'Backend returned {backend.returncode}')
        evidence = (out / 'sim.log').read_text(encoding='utf-8', errors='replace')
        for expected in ('selected_city=New York timezone=America/New_York',
                         'selected_city=Seoul timezone=Asia/Seoul',
                         'selected_city=Hwaseong-si timezone=Asia/Seoul'):
            if expected not in evidence:
                raise AssertionError(f'City-selection flow did not apply {expected}')
        call('quit')
        print(f'PASS: native English/Korean search and three city-selection flows; captures: {out}')
    finally:
        if connection:
            connection.close()
        for proc in (backend, sim):
            if proc and proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=6)
                except subprocess.TimeoutExpired:
                    proc.kill()
        log.close()


if __name__ == '__main__':
    main()
