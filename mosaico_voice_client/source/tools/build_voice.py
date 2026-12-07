"""Build official retained-system bundle with the pinned low-noise runner."""
import argparse
import importlib.util
import os
from pathlib import Path
import subprocess
import sys

PINNED = "7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe"

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", default="build")
    parser.add_argument("--sim", action="store_true", help="Build explicit native-simulator boundary; use a separate build directory")
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[1]
    workspace = project.parents[1]
    idf = Path(os.environ["IDF_PATH"])
    revision = subprocess.check_output(["git", "-C", str(idf), "rev-parse", "HEAD"], text=True).strip()
    if revision != PINNED:
        raise SystemExit("ESP-IDF revision does not match workspace pin")
    path = workspace / "submodule/esp-mosaico-utils/mosaico-tools/skills/idf-low-noise-build/scripts/idf_low_noise_build.py"
    spec = importlib.util.spec_from_file_location("idf_low_noise_build", path)
    runner = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = runner
    spec.loader.exec_module(runner)
    build = project / args.build_dir
    if args.sim and args.build_dir == "build":
        raise SystemExit("--sim requires a separate --build-dir (for example build-sim-home)")
    log_root = project / ".codex-runs/idf-low-noise-build"
    flags = ["-B", str(build), "-D", "IDF_TARGET=esp32s31", "-D", "CONFIGDEP_ENABLE=OFF"]
    # sdkconfig is per build directory; never toggle hardware outputs implicitly.
    extra = project / "sdkconfig.simulator.defaults"
    defaults = "sdkconfig.defaults;sdkconfig.application.defaults" + (";" + str(extra) if args.sim else "")
    flags += ["-D", "SDKCONFIG_DEFAULTS=" + defaults]
    existing = build / "sdkconfig"
    if existing.exists():
        selected_sim = "CONFIG_APP_VOICE_SIMULATOR=y" in existing.read_text()
        if selected_sim != args.sim:
            raise SystemExit("Existing build sdkconfig selects a different voice platform; choose a new build directory")
    if os.name == "nt":
        # GCC Windows canonicalization loses target C++/picolibc include paths.
        for kind in ("C", "CXX", "ASM"):
            flags += ["-D", f"CMAKE_{kind}_FLAGS=-no-canonical-prefixes"]
        flags += ["-D", "CMAKE_EXE_LINKER_FLAGS=-no-canonical-prefixes"]
    actions = ["reconfigure", "system-update-bundle"]
    if args.sim:
        # Cold bundle builds omit the native simulator flash image's OTA seed.
        # Keep IDF as its producer without compiling the unrelated ALL target.
        actions.append("blank_ota_data")
    for action in actions:
        result = runner.run_build_step(action=action, project=project, idf_path=idf,
            arguments=(flags if action == "reconfigure" else ["-B", str(build)]) + [action], log_root=log_root)
        if result:
            return result
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
