"""Read-only verification of the generated bundle against its pinned product contract."""
import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

project = Path(__file__).resolve().parents[1]
workspace = project.parents[1]
utils = workspace / "submodule/esp-mosaico-utils"
sys.path.insert(0, str(utils / "ESP-Iris/components/esp_iris/tools"))
from iris_gateway.system_update import load_system_update_bundle
from iris_gateway.firmware import inspect_firmware_image

parser = argparse.ArgumentParser()
parser.add_argument("--build-dir", default="build")
args = parser.parse_args()
build = project / args.build_dir
path = build / "mosaico_voice_client-system-update.irisfw"
contract = json.loads((utils / "mosaico-tools/product_contract.json").read_text())
bundle = load_system_update_bundle(path)
assert bundle.chip_id == 0x20 and bundle.flash_size == 16 * 1024 * 1024
components = [c.as_dict() for c in bundle.components]
assert [c["kind"] for c in components] == ["partition_table", "application", "data"]
assert {c["file"] for c in components} == {"partition-table.bin", "ota_0.bin", "ui_apps.bin"}
ptable, app, resource = bundle.components
assert ptable.target_offset == contract["partition_table_offset"]
assert hashlib.sha256(ptable.data).hexdigest() == bundle.target_layout_sha256
layout = {}
for offset in range(0, len(ptable.data), 32):
    magic, typ, subtype, start, size, name, flags = struct.unpack_from("<HBBII16sI", ptable.data, offset)
    if magic != 0x50AA:
        break
    layout[name.split(b"\0", 1)[0].decode()] = [typ, subtype, start, size, flags]
type_ids = {"app": 0, "data": 1}
subtype_ids = {"ota": 0, "phy": 1, "nvs": 2, "coredump": 3, "test": 0x20}
for name, (typ, subtype, start, size, flags) in contract["immutable_layout"].items():
    assert layout[name] == [type_ids[typ], subtype_ids[subtype], start, size, 0], name
    for c in bundle.components:
        assert c.target_offset + c.size <= start or c.target_offset >= start + size, (name, c.filename)
assert layout["main_app"][:3] == [0, 0x10, app.target_offset]
assert layout["ui_apps"][:3] == [1, 0x40, resource.target_offset]
assert app.size <= layout["main_app"][3] and resource.size <= layout["ui_apps"][3]
firmware = inspect_firmware_image(app.data)
assert firmware.chip_id == 0x20 and firmware.project_name == "mosaico_voice_client"
assert app.data == (build / "mosaico_voice_client.bin").read_bytes()
assert resource.data == (build / "ui_apps.bin").read_bytes()
result = dict(status="passed", bundle=str(path), size=path.stat().st_size,
              sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
              bundle_inspection=bundle.as_dict(), firmware=firmware.as_dict(),
              immutable_prefix_preserved=True, bootloader_or_vibe_mode_image=False,
              partitions=layout, hardware_validation="not_run")
(build / "bundle-verification.json").write_text(json.dumps(result, indent=2) + "\n")
print(json.dumps(result, indent=2))
