import pytest
from fastapi.testclient import TestClient
from starlette.websockets import WebSocketDisconnect

from mosaico_voice_server.app import create_app
from mosaico_voice_server.config import Settings
from mosaico_voice_server.providers import OfflineProviders


class Advertisement:
    def __init__(self): self.started = self.closed = False
    async def start(self): self.started = True
    async def close(self): self.closed = True


@pytest.mark.parametrize('host', ['192.168.1.3','172.30.1.95','10.0.0.5'])
def test_explicit_home_mode_needs_no_token_or_tls(host):
    assert Settings(token='', host=host, home_lan=True).home_lan


@pytest.mark.parametrize('host', ['0.0.0.0','8.8.8.8','127.0.0.1','localhost','169.254.1.3','192.0.2.3','::'])
def test_home_mode_rejects_wildcard_public_and_non_lan_bindings(host):
    with pytest.raises(ValueError): Settings(token='',host=host,home_lan=True)


def test_normal_mode_still_requires_token_and_lan_tls():
    with pytest.raises(ValueError): Settings(token='')
    with pytest.raises(ValueError): Settings(token='test',host='192.168.1.3')


def test_private_device_connects_without_authorization_only_in_home_mode():
    ad = Advertisement()
    settings = Settings(token='',host='192.168.1.3',home_lan=True)
    with TestClient(create_app(settings,OfflineProviders(0),advertiser=ad),client=('192.168.1.20',50000)) as c:
        assert ad.started and c.get('/healthz').json()['ready']
        with c.websocket_connect('/v1/device') as ws:
            assert ws.receive_json()['type'] == 'session.ready'
    assert ad.closed


def test_public_peer_is_refused_even_in_home_mode():
    settings = Settings(token='',host='192.168.1.3',home_lan=True)
    with TestClient(create_app(settings,OfflineProviders(0),advertiser=Advertisement()),client=('8.8.8.8',50000)) as c:
        with pytest.raises(WebSocketDisconnect):
            with c.websocket_connect('/v1/device'): pass


def test_failed_models_are_not_advertised():
    class Broken(OfflineProviders):
        async def preflight(self): raise RuntimeError()
    ad = Advertisement()
    settings = Settings(token='',host='192.168.1.3',home_lan=True)
    with TestClient(create_app(settings,Broken(),advertiser=ad)) as c:
        assert not ad.started
        assert c.get('/healthz').status_code == 503


def test_env_home_mode_autodetects_host_and_defaults_to_live(monkeypatch):
    from mosaico_voice_server import discovery
    monkeypatch.setattr(discovery,'detect_home_ipv4',lambda:'172.30.1.95')
    for key in ('MOSAICO_DEVICE_TOKEN','MOSAICO_HOST','MOSAICO_MODE'):
        monkeypatch.delenv(key,raising=False)
    monkeypatch.setenv('MOSAICO_HOME_LAN','1')
    settings = Settings.from_env()
    assert settings.home_lan and settings.host == '172.30.1.95' and settings.mode == 'live'
