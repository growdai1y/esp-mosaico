"""Send a text question through the physical client and verify speaker playback ACK.

Uses only the workspace's public mosaico.py CLI; the voice application must run.
"""
import argparse
import base64
import json
from pathlib import Path
import subprocess
import sys
import time


class RpcError(RuntimeError):
    def __init__(self, message, code=None):
        super().__init__(message)
        self.code = code


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--device-id', required=True)
    parser.add_argument('--text', default='오늘 날씨 어때?')
    parser.add_argument('--workspace', type=Path, default=Path('C:/dev/esp-mosaico-sdk/vibe-workspace'))
    parser.add_argument('--timeout', type=float, default=180)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()

    def report(status):
        value = dict(question=args.text, device_id=args.device_id, result=status)
        if args.output:
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding='utf-8')
        return value

    def rpc(method, text=''):
        command = [sys.executable, '-X', 'utf8', str(args.workspace / 'mosaico.py'),
                   'iris', 'rpc', '0x4d56', str(method), '--project', 'projects/mosaico_voice_client',
                   '--device-id', args.device_id, '--payload-hex', text.encode('utf-8').hex(), '--json']
        result = subprocess.run(command, cwd=args.workspace, capture_output=True, encoding='utf-8', timeout=20)
        if result.returncode:
            message = result.stdout.strip() or result.stderr.strip()
            try:
                code = json.loads(result.stdout).get('error')
            except (ValueError, AttributeError):
                code = None
            raise RpcError(message, code)
        envelope = json.loads(result.stdout)
        return json.loads(base64.b64decode(envelope['response']['payload_base64']))

    before = rpc(2)
    if not before['ready'] or before['active'] or before['pending']:
        raise RuntimeError('Device is not ready and idle; no question sent')
    old_turn = before['turn_id']
    acknowledgement = rpc(1, args.text)
    if acknowledgement != {'queued': True}:
        raise RuntimeError(f'Question was not queued: {acknowledgement}')
    print('Question queued; listen to the Mosaico speaker.', flush=True)
    deadline = time.monotonic() + args.timeout
    while time.monotonic() < deadline:
        try:
            status = rpc(2)
        except RpcError as exc:
            if exc.code != 'device_unavailable':
                raise
            # A read-only status retry never sends the question again.
            time.sleep(1)
            continue
        if status['turn_id'] != old_turn:
            if status['last_error']:
                raise RuntimeError(json.dumps(report(status), ensure_ascii=False))
            if status['stage'] == 'completed':
                if not status['playback_finished'] or status['played_bytes'] <= 0:
                    raise RuntimeError('Turn completed without positive playback acknowledgement')
                print(json.dumps(report(status), ensure_ascii=False, indent=2))
                return
        time.sleep(1)
    raise TimeoutError('Text test still pending; inspect the existing turn before retrying')


if __name__ == '__main__':
    main()
