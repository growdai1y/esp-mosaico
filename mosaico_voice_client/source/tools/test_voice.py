"""Run host tests, including the real audio driver with a 100 Hz fake clock."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="gcc")
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[1]
    runs = project / ".codex-runs/native-tests"
    runs.mkdir(parents=True, exist_ok=True)
    cases = {
        "voice_wire": ["tests/test_voice_wire.c"],
        "voice_frame": ["tests/test_voice_frame.c"],
        "voice_home": ["tests/test_voice_home.c"],
        "voice_discovery": ["tests/test_voice_discovery.c", "components/app_voice_transport/voice_discovery.c"],
        "voice_connection": ["tests/test_voice_connection.c"],
        "voice_socket": ["tests/test_voice_socket.c", "components/app_voice_transport/voice_socket.c"],
        "voice_error": ["tests/test_voice_error.c"],
        "voice_text_rpc": ["tests/test_voice_text_rpc.c", "components/app_voice_transport/voice_text_rpc.c"],
        "voice_preferences": ["tests/test_voice_preferences.c", "components/app_voice_transport/voice_preferences.c"],
        "voice_volume": ["tests/test_voice_volume.c", "components/app_voice_audio/voice_volume.c"],
        "voice_audio": ["tests/test_voice_audio.c", "components/app_voice_audio/app_voice_audio.c", "components/app_voice_audio/voice_volume.c"],
    }
    with tempfile.TemporaryDirectory(dir=runs) as output:
        for name, sources in cases.items():
            executable = Path(output) / (name + ".exe")
            command = [args.cc, "-O2", "-Wall", "-Wextra", "-Werror",
                "-I", "components/app_voice_transport", "-I", "tests/audio_stubs",
                "-I", "components/app_voice_audio/include", "-I", "components/app_voice_audio", *sources, "-o", str(executable)]
            # GCC response files keep Windows process command lines short and stable.
            response = Path(output) / (name + ".rsp")
            response.write_text("\n".join('"' + value.replace("\\", "/").replace('"', '\\"') + '"' for value in command[1:]))
            subprocess.run([args.cc, "@" + str(response)], cwd=project, check=True)
            subprocess.run([str(executable)], cwd=project, check=True)
            print(name + ": PASS", flush=True)
    subprocess.run([sys.executable, "-m", "unittest", "discover", "-s", "tests", "-p", "test_build_voice.py"], cwd=project, check=True)
    print("build_orchestration: PASS", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
