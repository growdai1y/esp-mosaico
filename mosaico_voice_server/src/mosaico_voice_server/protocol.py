from dataclasses import dataclass
import struct
from uuid import UUID

SUPPORTED_LANGUAGES = tuple("en ko ja ar bg cs da de el es et fi fr hi hr hu id it lt lv nl pl pt ro ru sk sl sv tr uk vi".split())

MAX_INPUT = 960000
MAX_OUTPUT = 5760000
EXPRESSIONS = ("neutral", "attentive", "curious", "warm", "happy", "concerned")
HEADER = struct.Struct("<BBH16s16sIII")


class ProtocolError(ValueError):
    pass


def integer(value, minimum=0, maximum=2**32 - 1):
    if type(value) is not int or not minimum <= value <= maximum:
        raise ProtocolError("invalid integer")
    return value


@dataclass(frozen=True)
class AudioChunk:
    kind: int
    session_id: UUID
    turn_id: UUID
    seq: int
    index: int
    pcm: bytes

    @classmethod
    def decode(cls, raw: bytes):
        if len(raw) < HEADER.size:
            raise ProtocolError("short audio header")
        version, kind, reserved, session, turn, seq, index, size = HEADER.unpack_from(raw)
        if version != 1 or kind not in (1, 2) or reserved != 0:
            raise ProtocolError("unsupported audio header")
        if not size or size > 4096 or size % 2 or len(raw) != HEADER.size + size:
            raise ProtocolError("invalid PCM length")
        return cls(kind, UUID(bytes=session), UUID(bytes=turn), seq, index, raw[48:])

    def encode(self):
        raw = HEADER.pack(1, self.kind, 0, self.session_id.bytes, self.turn_id.bytes,
                          self.seq, self.index, len(self.pcm)) + self.pcm
        self.decode(raw)
        return raw


class Credit:
    def __init__(self):
        self.available = 0
        self.received = -1

    def update(self, available, received, sent_sizes):
        integer(available, 0, 65536)
        integer(received, -1, len(sent_sizes) - 1)
        if received < self.received:
            raise ProtocolError("credit acknowledgment moved backwards")
        self.available, self.received = available, received

    def allowance(self, sent_sizes):
        return max(0, self.available - sum(sent_sizes[self.received + 1:]))
