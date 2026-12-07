import logging
import argparse
import os

import uvicorn

from .app import create_app
from .config import Settings


def main():
    parser = argparse.ArgumentParser(description="Mosaico PC voice server")
    parser.add_argument("--home-lan", action="store_true", help="Advertise trusted home Wi-Fi server without TLS or token")
    parser.add_argument("--host", help="Specific private IPv4 for home mode")
    parser.add_argument("--port", type=int)
    parser.add_argument("--mode", choices=("live", "offline", "local-demo"))
    args = parser.parse_args()
    if args.home_lan:
        os.environ["MOSAICO_HOME_LAN"] = "1"
    for name in ("host", "port", "mode"):
        value = getattr(args, name)
        if value is not None:
            os.environ[f"MOSAICO_{name.upper()}"] = str(value)
    settings = Settings.from_env()
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    uvicorn.run(create_app(settings), host=settings.host, port=settings.port,
                ssl_certfile=settings.cert, ssl_keyfile=settings.key,
                ws_max_size=16384, ws_max_queue=16, access_log=False,
                proxy_headers=False)


if __name__ == "__main__":
    main()
