"""Explicit one-time download of pinned local voice weights; never runs at startup."""
from .neural_tts import MODEL_DIR

REPOSITORY = "supertone-oss-archive/supertonic-3"
REVISION = "aafc6e32416a594460b32413efc49d7fe4ce6d46"


def main():
    from huggingface_hub import snapshot_download
    import os
    target = os.environ.get("MOSAICO_LOCAL_MODEL_DIR", str(MODEL_DIR))
    path = snapshot_download(REPOSITORY, revision=REVISION, local_dir=target,
                             allow_patterns=["onnx/*", "voice_styles/*", "LICENSE", "README.md"])
    print(path)


if __name__ == "__main__":
    main()
