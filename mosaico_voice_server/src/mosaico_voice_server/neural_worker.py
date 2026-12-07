"""Resident local TTS worker. Never downloads weights or evaluates input as code."""


def main():
    import numpy as np
    import soundfile as sf
    import soxr
    from supertonic import TTS
    from .voice_effect import apply_voice_pitch

    from .worker_runtime import serve
    tts, style = None, None
    def handle(request):
        nonlocal tts, style
        if tts is None:
            tts = TTS(model_dir=request["model_dir"], auto_download=False,
                      intra_op_num_threads=4, inter_op_num_threads=1)
            style = tts.get_voice_style(request["voice"])
        if request["output"]:
            audio, _ = tts.synthesize(request["text"], voice_style=style, lang=request["language"],
                                      total_steps=8, speed=request["speed"])
            samples = soxr.resample(np.asarray(audio).reshape(-1), tts.sample_rate, 24000)
            samples = apply_voice_pitch(samples, 24000, request["pitch"])
            sf.write(request["output"], samples, 24000, subtype="PCM_16")
    serve(handle)


if __name__ == "__main__":
    main()
