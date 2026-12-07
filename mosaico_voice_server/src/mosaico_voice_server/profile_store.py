"""Small durable user profile; every read comes from the JSON file."""
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import tempfile

DEFAULT_PROFILE_PATH = Path(__file__).resolve().parents[2] / 'data' / 'user_profile.json'


class ProfileStore:
    def __init__(self, path):
        self.path = Path(path).expanduser().resolve()

    def read(self):
        if not self.path.exists():
            return {}
        with self.path.open('rb') as stream:
            raw = stream.read(8193)
        if len(raw) > 8192:
            raise ValueError('Profile file too large')
        value = json.loads(raw)
        if not isinstance(value, dict):
            raise ValueError('Invalid profile file')
        location = value.get('location')
        if value.get('version') != 1 or location is not None and (not isinstance(location, str) or not 1 <= len(location) <= 120 or any(ord(c) < 32 for c in location)):
            raise ValueError('Invalid profile file')
        return {'location': location} if location else {}

    def update_location(self, location):
        if not isinstance(location, str) or len(location) > 120 or any(ord(c) < 32 for c in location):
            raise ValueError('Invalid profile location')
        value = {'version': 1, 'location': location.strip() or None,
                 'updated_at': datetime.now(timezone.utc).isoformat(timespec='seconds')}
        self.path.parent.mkdir(parents=True, exist_ok=True)
        fd, temporary = tempfile.mkstemp(prefix='.profile-', suffix='.tmp', dir=self.path.parent)
        try:
            with os.fdopen(fd, 'w', encoding='utf-8') as stream:
                json.dump(value, stream, ensure_ascii=False, indent=2)
                stream.write('\n')
                stream.flush()
                os.fsync(stream.fileno())
            os.replace(temporary, self.path)
        finally:
            Path(temporary).unlink(missing_ok=True)
