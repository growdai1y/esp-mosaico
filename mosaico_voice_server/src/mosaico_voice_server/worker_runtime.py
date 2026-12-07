"""Private JSON-lines control channel; model diagnostics never enter the channel."""
import json
import sys


def serve(handler):
    output = sys.stdout.buffer
    sys.stdout = sys.stderr
    for line in sys.stdin.buffer:
        if len(line) > 32769:
            raise ValueError('Request too large')
        request = json.loads(line)
        handler(request['payload'])
        output.write(json.dumps(dict(id=request['id'], ok=True)).encode('ascii') + b'\n')
        output.flush()
