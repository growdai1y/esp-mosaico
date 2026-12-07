import pytest


@pytest.fixture(autouse=True)
def isolated_history(tmp_path, monkeypatch):
    # Tests must never read or write the household's real conversation archive.
    monkeypatch.setattr('mosaico_voice_server.config.DEFAULT_HISTORY_PATH', tmp_path/'chat.sqlite3')
