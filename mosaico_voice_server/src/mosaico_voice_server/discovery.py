"""Explicit trusted-home DNS-SD discovery; never broadcasts credentials."""
import inspect
import ipaddress
import re
import socket

from zeroconf import IPVersion, ServiceInfo
from zeroconf.asyncio import AsyncZeroconf

SERVICE_TYPE = "_mosaico-voice._tcp.local."
_NETWORKS = tuple(ipaddress.ip_network(n) for n in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16"))


def is_home_ipv4(host):
    try:
        address = ipaddress.ip_address(host)
        return any(address in network for network in _NETWORKS)
    except ValueError:
        return False


def detect_home_ipv4():
    # UDP connect selects the default route without sending a packet.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as connection:
        connection.connect(("192.0.2.1", 9))
        host = connection.getsockname()[0]
    if not is_home_ipv4(host):
        raise ValueError("No private IPv4 default route; specify MOSAICO_HOST")
    return host


class HomeAdvertisement:
    def __init__(self, host, port):
        self.host, self.port, self.service = host, port, None

    async def start(self):
        hostname = re.sub(r"[^a-zA-Z0-9-]", "-", socket.gethostname())[:50] or "mosaico-pc"
        info = ServiceInfo(SERVICE_TYPE, f"Mosaico-{hostname}.{SERVICE_TYPE}",
                           parsed_addresses=[self.host], port=self.port,
                           server=f"{hostname}.local.",
                           properties={"version": "1", "path": "/v1/device", "auth": "none",
                                       "mode": "home", "transport": "ws"})
        self.service = AsyncZeroconf(interfaces=[self.host], ip_version=IPVersion.V4Only)
        try:
            announcement = await self.service.async_register_service(info, allow_name_change=True)
            if inspect.isawaitable(announcement):
                await announcement
        except BaseException:
            await self.close()
            raise

    async def close(self):
        service, self.service = self.service, None
        if service:
            try:
                await service.async_unregister_all_services()
            finally:
                await service.async_close()
