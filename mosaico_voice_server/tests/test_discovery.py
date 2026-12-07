import pytest
from mosaico_voice_server.discovery import HomeAdvertisement, SERVICE_TYPE


async def test_advertisement_contains_only_home_protocol_and_closes(monkeypatch):
    from mosaico_voice_server import discovery
    events=[]
    class Fake:
        def __init__(self, **kwargs): events.append(('interfaces',kwargs['interfaces']))
        async def async_register_service(self, info, **kwargs): events.append(('register',info))
        async def async_unregister_all_services(self): events.append(('unregister',None))
        async def async_close(self): events.append(('close',None))
    monkeypatch.setattr(discovery,'AsyncZeroconf',Fake)
    ad=HomeAdvertisement('192.168.1.3',8765)
    await ad.start()
    info=next(value for kind,value in events if kind=='register')
    assert info.type == SERVICE_TYPE
    assert info.port == 8765 and info.parsed_addresses() == ['192.168.1.3']
    assert info.decoded_properties == {'version':'1','path':'/v1/device','auth':'none','mode':'home','transport':'ws'}
    await ad.close()
    assert [kind for kind,_ in events][-2:] == ['unregister','close']


async def test_registration_failure_releases_multicast_socket(monkeypatch):
    from mosaico_voice_server import discovery
    closed=[]
    class Fake:
        def __init__(self, **kwargs): pass
        async def async_register_service(self,*a,**kw): raise OSError('network unavailable')
        async def async_unregister_all_services(self): pass
        async def async_close(self): closed.append(True)
    monkeypatch.setattr(discovery,'AsyncZeroconf',Fake)
    with pytest.raises(OSError): await HomeAdvertisement('192.168.1.3',8765).start()
    assert closed
