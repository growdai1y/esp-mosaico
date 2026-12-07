import pytest

from mosaico_voice_server.config import Settings
from mosaico_voice_server.providers import LiveProviders, LocalDemoProviders


@pytest.mark.parametrize('profile', ['voice', 'standard'])
def test_env_execution_profile_reaches_both_real_cli_providers(monkeypatch, profile):
    monkeypatch.setenv('MOSAICO_DEVICE_TOKEN', 'test')
    monkeypatch.setenv('MOSAICO_CODEX_PROFILE', profile)
    settings = Settings.from_env()
    assert settings.codex_profile == profile
    for provider in (LiveProviders(settings), LocalDemoProviders(settings)):
        assert provider.runner.execution_profile == profile


def test_invalid_profile_env_fails_at_settings_boundary(monkeypatch):
    monkeypatch.setenv('MOSAICO_DEVICE_TOKEN', 'test')
    monkeypatch.setenv('MOSAICO_CODEX_PROFILE', 'unsupported')
    with pytest.raises(ValueError):
        Settings.from_env()
