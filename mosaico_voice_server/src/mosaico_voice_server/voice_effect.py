"""Gentle youthful pitch adjustment; no recordings or voice cloning."""
import numpy as np
from pedalboard import time_stretch


def apply_voice_pitch(samples, sample_rate, semitones):
    if not 0 <= semitones <= 8:
        raise ValueError("Local pitch must be between 0 and 8 semitones")
    samples = np.asarray(samples, dtype=np.float32).reshape(-1)
    if semitones == 0:
        return samples
    # Preserve vocal formants and duration to avoid a chipmunk/baby effect.
    result = time_stretch(samples, sample_rate, stretch_factor=1.0,
        pitch_shift_in_semitones=semitones, preserve_formants=True,
        high_quality=True, transient_mode="smooth")
    result = np.asarray(result, dtype=np.float32).reshape(-1)
    peak = float(np.max(np.abs(result))) if len(result) else 0
    if peak > .98:
        result *= .98 / peak
    return result
