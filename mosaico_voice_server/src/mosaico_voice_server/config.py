from dataclasses import dataclass, field
import os
from pathlib import Path
from .neural_tts import MODEL_DIR, VOICES
from .local_stt import STT_MODEL_DIR, DEFAULT_STT_THREADS
from .profile_store import DEFAULT_PROFILE_PATH
DEFAULT_HISTORY_PATH = DEFAULT_PROFILE_PATH.parent / 'chat_history.sqlite3'


@dataclass(frozen=True)
class Settings:
    token: str = field(repr=False)
    host: str = "127.0.0.1"
    port: int = 8765
    mode: str = "offline"
    home_lan: bool = False
    cert: str | None = None
    key: str | None = None
    codex: str = "codex"
    codex_profile: str = "voice"
    fast_weather: bool = True
    model: str | None = None
    profile_path: str = str(DEFAULT_PROFILE_PATH)
    history_path: str = field(default_factory=lambda: str(DEFAULT_HISTORY_PATH))
    context_threshold: int = 6000
    stt_model: str = "gpt-4o-mini-transcribe"
    stt_backend: str = "local"
    local_stt_model_dir: str = str(STT_MODEL_DIR)
    stt_threads: int = DEFAULT_STT_THREADS
    tts_model: str = "gpt-4o-mini-tts"
    voice: str = "coral"
    tts_backend: str = "supertonic"
    windows_voice: str = "Microsoft Heami Desktop"
    local_model_dir: str = str(MODEL_DIR)
    local_voice: str = "F4"
    local_speed: float = 1.0
    local_pitch: float = 1.5
    interaction_interval: float = 1.0
    input_timeout: float = 30.0
    stt_timeout: float = 30.0
    codex_timeout: float = 120.0
    tts_timeout: float = 45.0
    credit_timeout: float = 10.0
    turn_timeout: float = 240.0
    ping_interval: float = 5.0
    peer_timeout: float = 15.0
    offline_delay: float = 2.2

    def __post_init__(self):
        from .discovery import is_home_ipv4
        if type(self.fast_weather) is not bool:
            raise ValueError('Fast weather must be boolean')
        if self.codex_profile not in {'voice', 'standard'}:
            raise ValueError('Codex execution profile must be voice or standard')
        if type(self.context_threshold) is not int or not 1000 <= self.context_threshold <= 32000:
            raise ValueError('Context threshold must be 1000..32000 estimated tokens')
        if (not self.token and not self.home_lan) or len(self.token) > 1024:
            raise ValueError("MOSAICO_DEVICE_TOKEN is required (max 1024 characters)")
        if self.mode not in {"offline", "live", "local-demo"}:
            raise ValueError("mode must be offline, live or local-demo")
        if self.tts_backend not in {"supertonic", "windows", "openai"}:
            raise ValueError("TTS backend must be supertonic, windows or openai")
        if self.stt_backend not in {"local", "openai"} or type(self.stt_threads) is not int or not 1 <= self.stt_threads <= 16:
            raise ValueError("Invalid STT backend or CPU thread count")
        if self.local_voice not in VOICES or not .8 <= self.local_speed <= 1.3 or not 0 <= self.local_pitch <= 8:
            raise ValueError("Unsupported local voice or speed")
        if bool(self.cert) != bool(self.key):
            raise ValueError("TLS certificate and key must be provided together")
        if self.home_lan and (not is_home_ipv4(self.host) or self.cert or self.key):
            raise ValueError("Home mode requires a specific RFC1918 IPv4 and plain WS")
        if not self.home_lan and self.host not in {"127.0.0.1", "localhost", "::1"} and not self.cert:
            raise ValueError("LAN binding requires TLS certificate and key")
        if self.cert and not all(Path(p).is_file() for p in (self.cert, self.key)):
            raise ValueError("TLS files do not exist")
        if not 1 <= self.port <= 65535:
            raise ValueError("invalid port")
        for name in ("interaction_interval", "input_timeout", "stt_timeout", "codex_timeout",
                     "tts_timeout", "credit_timeout", "turn_timeout", "ping_interval", "peer_timeout"):
            if getattr(self, name) <= 0:
                raise ValueError(f"{name} must be positive")

    @classmethod
    def from_env(cls, *, token=None):
        from .discovery import detect_home_ipv4
        if os.environ.get('MOSAICO_FAST_WEATHER','1') not in {'0','1'}:
            raise ValueError('MOSAICO_FAST_WEATHER must be 0 or 1')
        home = os.environ.get("MOSAICO_HOME_LAN", "0") == "1"
        return cls(token=token if token is not None else os.environ.get("MOSAICO_DEVICE_TOKEN", ""),
                   home_lan=home,
                   host=os.environ.get("MOSAICO_HOST") or (detect_home_ipv4() if home else "127.0.0.1"),
                   port=int(os.environ.get("MOSAICO_PORT", "8765")),
                   mode=os.environ.get("MOSAICO_MODE", "live" if home else "offline"),
                   profile_path=os.environ.get("MOSAICO_PROFILE_PATH", str(DEFAULT_PROFILE_PATH)),
                   history_path=os.environ.get('MOSAICO_HISTORY_PATH', str(DEFAULT_HISTORY_PATH)),
                   context_threshold=int(os.environ.get('MOSAICO_CONTEXT_TOKENS', '6000')),
                   cert=os.environ.get("MOSAICO_TLS_CERT"), key=os.environ.get("MOSAICO_TLS_KEY"),
                   codex=os.environ.get("MOSAICO_CODEX", "codex"),
                   codex_profile=os.environ.get('MOSAICO_CODEX_PROFILE', 'voice'),
                   fast_weather=os.environ.get('MOSAICO_FAST_WEATHER','1')=='1',
                   model=os.environ.get("MOSAICO_CODEX_MODEL"),
                   stt_model=os.environ.get("MOSAICO_STT_MODEL", "gpt-4o-mini-transcribe"),
                   stt_backend=os.environ.get("MOSAICO_STT_BACKEND", "local"),
                   local_stt_model_dir=os.environ.get("MOSAICO_LOCAL_STT_MODEL_DIR", str(STT_MODEL_DIR)),
                   stt_threads=int(os.environ.get("MOSAICO_STT_THREADS", str(DEFAULT_STT_THREADS))),
                   tts_model=os.environ.get("MOSAICO_TTS_MODEL", "gpt-4o-mini-tts"),
                   voice=os.environ.get("MOSAICO_VOICE", "coral"),
                   tts_backend=os.environ.get("MOSAICO_TTS_BACKEND", "supertonic"),
                   windows_voice=os.environ.get("MOSAICO_WINDOWS_VOICE", "Microsoft Heami Desktop"),
                   local_model_dir=os.environ.get("MOSAICO_LOCAL_MODEL_DIR", str(MODEL_DIR)),
                   local_voice=os.environ.get("MOSAICO_LOCAL_VOICE", "F4"),
                   local_speed=float(os.environ.get("MOSAICO_LOCAL_SPEED", "1.0")),
                   local_pitch=float(os.environ.get("MOSAICO_LOCAL_PITCH", "1.5")))
