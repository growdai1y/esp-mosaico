"""Explicit one-time download; normal STT never downloads models."""
import os
from .local_stt import STT_MODEL_DIR

REPOSITORY = "Systran/faster-whisper-small"
REVISION = "536b0662742c02347bc0e980a01041f333bce120"


def main():
    from huggingface_hub import snapshot_download
    target = os.environ.get("MOSAICO_LOCAL_STT_MODEL_DIR", str(STT_MODEL_DIR))
    path = snapshot_download(REPOSITORY, revision=REVISION, local_dir=target,
        allow_patterns=["model.bin", "config.json", "tokenizer.json", "vocabulary.*",
                        "preprocessor_config.json", "README.md", "LICENSE*"])
    print(path)


if __name__ == "__main__":
    main()
