"""Run this checkout with the installed native Mosaico simulator helper."""
import importlib.util
from pathlib import Path
import sys
import json
import socket
import subprocess
import time
import urllib.request
helper = Path.home() / '.codex/skills/mosaico-windows-sim/scripts/run_sim.py'
spec = importlib.util.spec_from_file_location('native_mosaico', helper)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
root = Path(__file__).resolve().parents[2]
module.PROJECTS = root
module.UTILS = root / 'vibe-workspace/submodule/esp-mosaico-utils'
def start_live(command, report, out, log):
    # Keep the project's documented controller address stable.
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 8800))
    command += ['--web', '8800', '--web-dir', str(module.SDK / 'esp32sim-web')]
    with log.open('wb') as stream:
        process = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=stream,
                                   stderr=subprocess.STDOUT, creationflags=subprocess.CREATE_NO_WINDOW)
    url = 'http://127.0.0.1:8800/'
    try:
        for _ in range(50):
            if process.poll() is not None:
                raise RuntimeError(f'Simulator exited; see {log}')
            try:
                with urllib.request.urlopen(url, timeout=0.5) as response:
                    if response.status == 200:
                        break
            except OSError:
                time.sleep(0.2)
        else:
            raise RuntimeError(f'Simulator controller unavailable; see {log}')
        report.update(mode='live', pid=process.pid, url=url, status='running')
        (out / 'session.json').write_text(json.dumps(report), encoding='utf-8')
        print(json.dumps(report))
        return 0
    except BaseException:
        process.terminate(); process.wait(timeout=5)
        raise
module.start_live = start_live
sys.argv = [str(helper), 'mosaico_coco', '--build-dir', 'build', *sys.argv[1:]]
raise SystemExit(module.main())
