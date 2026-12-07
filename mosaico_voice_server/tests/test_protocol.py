import struct
from uuid import UUID

import pytest

from mosaico_voice_server.protocol import AudioChunk, Credit, ProtocolError
from mosaico_voice_server.config import Settings

S = UUID("00112233-4455-6677-8899-aabbccddeeff")
T = UUID("ffeeddcc-bbaa-9988-7766-554433221100")


def test_audio_header_matches_independent_wire_fixture():
    raw = struct.pack("<BBH16s16sIII", 1, 1, 0, S.bytes, T.bytes, 9, 0, 2) + b"\x01\x00"
    chunk = AudioChunk.decode(raw)
    assert (chunk.session_id, chunk.turn_id, chunk.seq, chunk.index, chunk.pcm) == (S, T, 9, 0, b"\x01\x00")
    assert chunk.encode() == raw


@pytest.mark.parametrize("raw", [b"", b"\0" * 47,
    struct.pack("<BBH16s16sIII", 1, 1, 0, S.bytes, T.bytes, 1, 0, 3) + b"123",
    struct.pack("<BBH16s16sIII", 1, 1, 0, S.bytes, T.bytes, 1, 0, 4) + b"12",
    struct.pack("<BBH16s16sIII", 2, 1, 0, S.bytes, T.bytes, 1, 0, 2) + b"12"])
def test_corrupt_audio_never_decodes(raw):
    with pytest.raises(ProtocolError):
        AudioChunk.decode(raw)


def test_credit_reserves_chunks_still_in_flight():
    credit = Credit()
    credit.update(4096, -1, [])
    assert credit.allowance([1920]) == 2176
    credit.update(2176, 0, [1920, 1920])
    assert credit.allowance([1920, 1920]) == 256
    with pytest.raises(ProtocolError):
        credit.update(65536, 5, [1920, 1920])


def test_settings_require_auth_and_tls_outside_loopback():
    with pytest.raises(ValueError):
        Settings(token="")
    with pytest.raises(ValueError):
        Settings(token="test", host="0.0.0.0")
    assert Settings(token="test").host == "127.0.0.1"
