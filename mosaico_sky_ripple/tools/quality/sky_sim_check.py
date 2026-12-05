#!/usr/bin/env python3
"""Render repeatable sky scenarios using the real shared native UI."""
import argparse, json, os, socket, subprocess, sys, time
from pathlib import Path
app=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(app/'managed_components/espressif__esp-gsp/tools/sim_bridge'))
from rpc_client import Peer

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--sim',required=True)
    args=parser.parse_args()
    manifest=json.loads((app/'build-sim/water_backend-Release.json').read_text())
    out=app/'.codex-runs/sky-visibility'
    out.mkdir(parents=True,exist_ok=True)
    for name in ('day','night','rain','fog'):
        with socket.socket() as reserve:
            reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
        ready=out/f'{name}-{time.time_ns()}.json'
        backend=None;conn=None
        with (out/f'{name}.log').open('wb') as log:
            sim=subprocess.Popen([args.sim,'--bundle',manifest['bundle'],'--frames','0',
                '--headless','--backend-enable','--backend-required','--api-listen',
                f'tcp://127.0.0.1:{port}','--input-mode','api-exclusive','--ready-file',str(ready)],stdout=log,stderr=log)
            try:
                for _ in range(200):
                    if ready.exists():break
                    if sim.poll() is not None:raise RuntimeError('Simulator exited')
                    time.sleep(.05)
                info=json.loads(ready.read_text())
                assert info['pid']==sim.pid
                env=dict(os.environ,WATER_PREVIEW_SCENE=name)
                backend=subprocess.Popen([manifest['executable'],'--endpoint',info['backend'],
                    '--duration-ms','3500'],env=env,stdout=log,stderr=log)
                conn=socket.create_connection(('127.0.0.1',port),timeout=8)
                conn.settimeout(None)
                peer=Peer(conn.makefile('rb'),conn.makefile('wb'))
                time.sleep(2)
                result=peer.call('screenshot',{'path':str(out/f'{name}.png'),'format':'png'})
                assert 'error' not in result,result
                backend.wait(timeout=15)
                assert backend.returncode==0,backend.returncode
                peer.call('quit')
                sim.wait(timeout=8)
            finally:
                if conn:conn.close()
                for process in (backend,sim):
                    if process and process.poll() is None:
                        process.terminate();process.wait(timeout=8)
        evidence=(out/f'{name}.log').read_text(errors='replace')
        assert 'error=0' in evidence,evidence
        print(f'PASS: {name} native render and clean shutdown: {out/name}.png')
if __name__=='__main__':main()
