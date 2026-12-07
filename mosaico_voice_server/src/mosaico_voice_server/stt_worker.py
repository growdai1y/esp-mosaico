"""Internal local-only inference worker; transcript is never written to stdout/stderr."""
import json
from pathlib import Path
import wave


def main():
    from faster_whisper import WhisperModel
    import numpy as np
    from .worker_runtime import serve
    from .protocol import SUPPORTED_LANGUAGES
    model = None
    def handle(request):
        nonlocal model
        if model is None:
            model = WhisperModel(request["model_dir"], device="cpu", compute_type="int8",
                                 cpu_threads=request["threads"], num_workers=1, local_files_only=True)
        if not request["input"]:
            return
        # Our wire format is already fixed PCM; avoid unnecessary third-party codec decoding.
        with wave.open(request["input"], "rb") as source:
            if (source.getframerate(), source.getnchannels(), source.getsampwidth()) != (16000, 1, 2):
                raise ValueError("Unexpected input format")
            audio = np.frombuffer(source.readframes(480000), dtype="<i2").astype(np.float32) / 32768.0
        language = request.get("language")
        if language is not None and language not in SUPPORTED_LANGUAGES:
            raise ValueError("Unsupported language")
        segments, info = model.transcribe(audio, language=language, task="transcribe",
            beam_size=5, vad_filter=True, condition_on_previous_text=False,
            vad_parameters=dict(min_silence_duration_ms=300))
        # Transcription executes lazily: consume the generator inside this worker.
        parts, length = [], 0
        for segment in segments:
            part = segment.text.strip()
            if segment.no_speech_prob > .8:
                continue
            length += len(part) + 1
            if length > 8000:
                raise ValueError("Transcript exceeds limit")
            if part:
                parts.append(part)
        Path(request["output"]).write_text(json.dumps({"text": " ".join(parts), "language": info.language, "language_probability": float(info.language_probability)}, ensure_ascii=False), encoding="utf-8")
    serve(handle)


if __name__ == "__main__":
    main()
