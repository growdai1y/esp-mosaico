"""Independent multicast discovery and unauthenticated private-LAN WS check."""
import asyncio
import json
import argparse
from pathlib import Path

import websockets
from zeroconf import IPVersion, ServiceStateChange
from zeroconf.asyncio import AsyncServiceBrowser, AsyncServiceInfo, AsyncZeroconf
from mosaico_voice_server.discovery import SERVICE_TYPE, detect_home_ipv4


async def main(args):
    host = detect_home_ipv4()
    found = asyncio.Queue()
    def changed(zeroconf, service_type, name, state_change):
        if state_change in (ServiceStateChange.Added, ServiceStateChange.Updated):
            found.put_nowait(name)
    service = AsyncZeroconf(interfaces=[host], ip_version=IPVersion.V4Only)
    browser = AsyncServiceBrowser(service.zeroconf, SERVICE_TYPE, handlers=[changed])
    try:
        name = await asyncio.wait_for(found.get(), 12)
        info = AsyncServiceInfo(SERVICE_TYPE, name)
        assert await info.async_request(service.zeroconf, 3000), 'DNS-SD resolution failed'
        assert info.decoded_properties == dict(version='1', path='/v1/device', auth='none', mode='home', transport='ws')
        address = info.parsed_addresses()[0]
        uri = f'ws://{address}:{info.port}/v1/device'
        async with websockets.connect(uri, proxy=None) as ws:
            ready = json.loads(await asyncio.wait_for(ws.recv(), 5))
            assert ready['type'] == 'session.ready', ready
        print(json.dumps(dict(discovered=name, url=uri, ready=True, authorization=False)))
        if args.input:
            from mosaico_voice_server.smoke import exercise, read_input
            print(json.dumps(await exercise(uri, '', read_input(args.input), args.output), ensure_ascii=False))
    finally:
        await browser.async_cancel()
        await service.async_close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input', type=Path)
    parser.add_argument('--output', type=Path, default=Path('artifacts/home-response.wav'))
    asyncio.run(main(parser.parse_args()))
