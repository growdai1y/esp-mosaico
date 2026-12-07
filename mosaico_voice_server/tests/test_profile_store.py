import json
import pytest

from mosaico_voice_server.profile_store import ProfileStore


def test_location_survives_new_instance_and_can_be_forgotten(tmp_path):
    path = tmp_path/'profile.json'
    store = ProfileStore(path)
    assert store.read() == {}
    store.update_location('수원시 영통구')
    assert ProfileStore(path).read()['location'] == '수원시 영통구'
    assert json.loads(path.read_text(encoding='utf-8'))['version'] == 1
    ProfileStore(path).update_location('')
    assert ProfileStore(path).read() == {}


def test_failed_replace_preserves_previous_file(tmp_path, monkeypatch):
    import os
    path = tmp_path/'profile.json'
    store = ProfileStore(path)
    store.update_location('서울')
    def fail(*_): raise OSError('disk full')
    monkeypatch.setattr(os, 'replace', fail)
    with pytest.raises(OSError): store.update_location('부산')
    assert ProfileStore(path).read()['location'] == '서울'
    assert list(tmp_path.iterdir()) == [path]


def test_profile_is_read_from_disk_each_time(tmp_path):
    path = tmp_path/'profile.json'
    first, second = ProfileStore(path), ProfileStore(path)
    second.update_location('대전')
    assert first.read()['location'] == '대전'
