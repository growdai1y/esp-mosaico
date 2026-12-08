"""Boot the checked-in Coco release in the Windows native Mosaico simulator."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import socket
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import time
from urllib.request import urlopen
from zipfile import ZipFile

from dotenv import dotenv_values

ROOT = Path(__file__).resolve().parents[1]
AREA = ROOT / 'build/native-esp32sim'
CONTROLLER = 'http://127.0.0.1:8800/run.html'
SSID = 'MocoSim'
PASSWORD = 'moco-sim-wifi'


def release_images(directory):
    bundle = ROOT / 'release/coco-1.0.0.irisfw'
    with ZipFile(bundle) as archive:
        manifest = json.loads(archive.read('manifest.json'))
        components = {component['kind']: component for component in manifest['components']}
        images = {}
        for kind in ('partition_table', 'application'):
            component = components[kind]
            data = archive.read(component['file'])
            if len(data) != component['size'] or hashlib.sha256(data).hexdigest() != component['sha256']:
                raise RuntimeError(f'Invalid release component: {kind}')
            filename = directory / f'{kind}.bin'
            filename.write_bytes(data)
            images[kind] = (component['target_offset'], filename)

    return images


def prepare_flash(directory, simulator_firmware):
    if simulator_firmware:
        firmware = AREA / 'firmware'
        images = {
            'partition_table': (0x8000, firmware / 'partition_table/partition-table.bin'),
            'application': (0x210000, firmware / 'mosaico_coco.bin'),
        }
    else:
        images = release_images(directory)
    partitions = images['partition_table'][1].read_bytes()
    for offset in range(0, len(partitions), 32):
        magic, _, _, address, size, label, _ = struct.unpack_from('<HBBII16sI', partitions, offset)
        if magic == 0x50AA and label.rstrip(b'\0') == b'sysmeta':
            break
    else:
        raise RuntimeError('Release partition table has no sysmeta partition')

    config = dotenv_values(ROOT / '.env', interpolate=False)
    api_key = config.get('OPENAI_API_KEY') or config.get('OPEN_API_KEY')
    if not api_key or len(api_key) > 1024 or any(not 33 <= ord(char) <= 126 for char in api_key):
        raise RuntimeError('Set OPENAI_API_KEY or OPEN_API_KEY in mosaico_coco/.env')
    source = directory / 'sysmeta.csv'
    sysmeta = directory / 'sysmeta.bin'
    with source.open('w', encoding='utf-8', newline='') as stream:
        rows = [
            ('key', 'type', 'encoding', 'value'),
            ('shared', 'namespace', '', ''),
            ('wifi_ssid', 'data', 'string', SSID),
            ('wifi_password', 'data', 'string', PASSWORD),
            ('coco_keys', 'namespace', '', ''),
            ('openai_api_key', 'data', 'string', api_key),
        ]
        telegram_chat_id = config.get('TELEGRAM_CHAT_ID')
        if telegram_chat_id is None:
            telegram_chat_id = config.get('TELEGRAM_DADDY_ID')
        if config.get('TELEGRAM_COCO_BOT_TOKEN') and telegram_chat_id:
            # The packaged release may still read the original NVS key.
            chat_id_key = 'chat_id' if simulator_firmware else 'daddy_id'
            rows.extend([
                ('coco_chat', 'namespace', '', ''),
                ('bot_token', 'data', 'string', config['TELEGRAM_COCO_BOT_TOKEN']),
                (chat_id_key, 'data', 'string', telegram_chat_id),
            ])
            for setting, key in (('TELEGRAM_CHAT_DISPLAY_NAME', 'display_name'),
                                 ('MOSAICO_CHAT_DISPLAY_NAME', 'mosaico_name')):
                display_name = (config.get(setting) or '').strip()
                if display_name and len(display_name.encode('utf-8')) <= 64 and not any(c in display_name for c in '\r\n\t'):
                    rows.append((key, 'data', 'string', display_name))
        csv.writer(stream).writerows(rows)
    generator = subprocess.run(
        [sys.executable, '-m', 'esp_idf_nvs_partition_gen', 'generate', str(source), str(sysmeta), hex(size)],
        capture_output=True,
    )
    source.unlink()
    if generator.returncode:
        raise RuntimeError('Could not generate the simulator settings partition')
    images['settings'] = (address, sysmeta)
    return images


def prepare_panel(web, microphone):
    page = web / 'run.html'
    original = page.read_text(encoding='utf-8')
    html = re.sub(r'<script src="coco-simulator-mic(?:-[0-9a-f]+)?\.js"(?: data-pcm-only)?></script>', '', original)
    html = html.replace('window.cocoSimulatorMic.serial(m); ', '')
    html = html.replace('(data, timing) => window.cocoSimulatorMic.touch(data, timing, linkSend)', 'linkSend')
    html = html.replace("classList.toggle('round', m.name === 'mosaico');", "classList.remove('round');")
    if microphone:
        script = ROOT / 'tools/coco-simulator-mic.js'
        bridge = script.read_bytes()
        name = 'coco-simulator-mic-' + hashlib.sha256(bridge).hexdigest()[:12] + '.js'
        (web / name).write_bytes(bridge)
        html = html.replace('<script src="touch-input.js"></script>',
                            f'<script src="touch-input.js"></script><script src="{name}" data-pcm-only></script>')
        html = html.replace("if (m.t === 'serial') { if", "if (m.t === 'serial') { window.cocoSimulatorMic.serial(m); if")
        html = html.replace("installTouchInput($('#lcd'), linkSend,",
                            "installTouchInput($('#lcd'), (data, timing) => window.cocoSimulatorMic.touch(data, timing, linkSend),")
    if html != original:
        page.write_text(html, encoding='utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--simulator-firmware', action='store_true')
    args = parser.parse_args()
    exe = AREA / 'target-main/release/esp32sim-s31.exe'
    web = AREA / 'source/web'
    bootloader = AREA / 'images/bootloader.bin'
    tools = Path(os.environ.get('IDF_TOOLS_PATH') or Path(os.environ['IDF_PATH']).parent / 'tools')
    roms = sorted(tools.glob('tools/esp-rom-elfs/*/esp32s31_rev0_rom.elf'))
    if not roms or not all(path.is_file() for path in (exe, bootloader, web / 'run.html')):
        raise RuntimeError('The local native ESP32sim binary, ROM, web assets and bootloader are required')
    if not args.check:
        with socket.socket() as listener:
            listener.bind(('127.0.0.1', 8800))
        if args.simulator_firmware:
            for _ in range(12):
                with socket.socket() as listener:
                    try:
                        listener.bind(('127.0.0.1', 8789))
                        break
                    except OSError:
                        time.sleep(0.25)
            else:
                raise RuntimeError('Coco simulator port 8789 is already in use')

    env = os.environ.copy()
    if args.simulator_firmware:
        env['ESP32SIM_MOSAICO_LCD_SPI3'] = '1'
    else:
        env.pop('ESP32SIM_MOSAICO_LCD_SPI3', None)
    log = AREA / 'release-simulator.log'
    with TemporaryDirectory(prefix='coco-sim-') as folder, log.open('wb') as stream:
        images = prepare_flash(Path(folder), args.simulator_firmware)
        command = [
            str(exe), '--board', 'mosaico', '--boot', 'rom', '--rom', str(roms[-1]),
            '--bootloader', str(bootloader), '--ptable', str(images['partition_table'][1]),
            '--wifi', f'ssid={SSID},chan=6,psk={PASSWORD}', '--net', 'nat',
        ]
        for kind in ('application', 'settings'):
            address, image = images[kind]
            command += ['--flash-at', f'{address:#x}={image}']
        if args.check:
            return subprocess.run(
                command + ['--exit-on', 'Mochi input: ready', '--timeout', '35s',
                           '--tft-png', str(AREA / 'release-screen.png')],
                env=env, stdout=stream, stderr=subprocess.STDOUT,
            ).returncode

        prepare_panel(web, args.simulator_firmware)
        process = subprocess.Popen(command + ['--web', '8800', '--web-dir', str(web)],
                                   env=env, stdout=stream, stderr=subprocess.STDOUT,
                                   stdin=subprocess.DEVNULL, creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            bridge = subprocess.Popen(['node', str(ROOT / 'tools/native-esp32sim-microphone.mjs'), str(process.pid)],
                                      stdout=stream, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                                      creationflags=subprocess.CREATE_NO_WINDOW) if args.simulator_firmware else None
            for _ in range(75):
                if process.poll() is not None or (bridge and bridge.poll() is not None):
                    break
                try:
                    with urlopen(CONTROLLER, timeout=0.5):
                        # Wait for the emulator to finish reading the temporary flash files.
                        if 'Mochi input: ready' in log.read_text(encoding='utf-8', errors='replace'):
                            print(f'Native ESP32sim running: {CONTROLLER}')
                            return 0
                except OSError:
                    pass
                time.sleep(0.25)
            raise RuntimeError(f'Coco did not reach input-ready state; see {log}')
        except BaseException:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=5)
            raise


if __name__ == '__main__':
    raise SystemExit(main())
