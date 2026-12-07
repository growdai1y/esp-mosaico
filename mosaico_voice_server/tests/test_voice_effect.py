import numpy as np
import pytest

from mosaico_voice_server.voice_effect import apply_voice_pitch
from mosaico_voice_server.config import Settings


def test_child_pitch_raises_voice_without_speeding_up_speech():
    rate = 24000
    source = (.25 * np.sin(2 * np.pi * 240 * np.arange(rate * 2) / rate)).astype(np.float32)
    output = apply_voice_pitch(source, rate, 5)
    # +5 semitones: 240 * 2^(5/12) = 320.36 Hz; duration must stay two seconds.
    assert abs(len(output) - len(source)) < rate * .02
    middle = output[rate//2:rate*3//2]
    peak = np.argmax(abs(np.fft.rfft(middle))) * rate / len(middle)
    assert 317 < peak < 324
    assert np.isfinite(output).all() and np.max(abs(output)) <= .98


def test_zero_pitch_preserves_original_samples():
    source = np.array([0, .1, -.2, 0], dtype=np.float32)
    assert np.array_equal(apply_voice_pitch(source, 24000, 0), source)


def test_child_default_and_out_of_range_pitch():
    assert Settings(token="test").local_pitch == 1.5
    for pitch in (-1, 15, float("nan")):
        with pytest.raises(ValueError):
            Settings(token="test", local_pitch=pitch)
