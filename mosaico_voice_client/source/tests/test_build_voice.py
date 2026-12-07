"""Build orchestration keeps simulator fixtures on official IDF targets."""
import importlib.util
import os
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import patch

path = Path(__file__).resolve().parents[1] / "tools/build_voice.py"
spec = importlib.util.spec_from_file_location("build_voice_test_subject", path)
build_voice = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build_voice)


class BuildVoiceTests(unittest.TestCase):
    def test_simulator_generates_official_blank_ota_data_without_full_build(self):
        steps = []
        runner = SimpleNamespace(run_build_step=lambda **kw: steps.append(kw) or 0)
        fake_spec = SimpleNamespace(name="fake_voice_build_runner", loader=SimpleNamespace(exec_module=lambda module: None))
        with patch.dict(os.environ, {"IDF_PATH": "C:/unused-idf"}), \
             patch.object(sys, "argv", ["build_voice.py", "--sim", "--build-dir", "build-sim-home"]), \
             patch.object(build_voice.subprocess, "check_output", return_value=build_voice.PINNED), \
             patch.object(build_voice.importlib.util, "spec_from_file_location", return_value=fake_spec), \
             patch.object(build_voice.importlib.util, "module_from_spec", return_value=runner):
            self.assertEqual(build_voice.main(), 0)
        self.assertEqual([s["action"] for s in steps], ["reconfigure", "system-update-bundle", "blank_ota_data"])
        self.assertEqual(steps[-1]["arguments"][-1], "blank_ota_data")


if __name__ == "__main__":
    unittest.main()
