// SPDX-License-Identifier: Apache-2.0
import { createHash } from 'node:crypto';
import { execFile, spawnSync } from 'node:child_process';
import { mkdtemp, readFile, rmdir, unlink, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { promisify } from 'node:util';
import { createReadStream, existsSync, readFileSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { extname, join, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { bridgePath, createWeatherNetwork, serveWeather } from './weather-net.mjs';
import { isRegion } from './region-state.mjs';

const project = fileURLToPath(new URL('../../', import.meta.url));
const runtime = resolve(project, '.codex-runs', 'esp32sim');
const site = join(runtime, 'site');
const build = resolve(project, 'build-iris');
const idf = resolve(process.env.IDF_PATH ?? 'D:/esp-mosaico/idf');
const python = process.env.MOSAICO_PYTHON ?? 'D:/esp-mosaico/idf-tools/python_env/idf6.2_py3.12_env/Scripts/python.exe';
const port = Number(process.argv[2] ?? 3232);
const recovery = resolve(project, '../../esp-mosaico/vibe-workspace/submodule/esp-mosaico-utils/firmware/recovery');
const sha256 = (buffer) => createHash('sha256').update(buffer).digest('hex');

const bootImages = new Map();
const factory = JSON.parse(readFileSync(join(recovery, 'manifest.json'), 'utf8')).images;
for (const image of Object.values(factory)) {
    const path = join(recovery, image.file);
    const data = readFileSync(path);
    if (data.length !== image.size || sha256(data) !== image.sha256) {
        throw new Error('Recovery image failed verification: ' + image.file);
    }
    bootImages.set(image.offset, path);
}

const previewApp = resolve(project, 'build-iris-sim', 'mosaico_sky_ripple.bin');
let previewAppOffset;
const application = JSON.parse(readFileSync(join(build, 'flasher_args.json'), 'utf8')).flash_files;
for (const [offset, name] of Object.entries(application)) {
    const image = join(build, name);
    if (name === 'bootloader/bootloader.bin' ||
            (name === 'ota_data_initial.bin' && bootImages.has(offset) && !existsSync(image))) {
        continue;
    }
    bootImages.set(offset, image);
    if (name === 'mosaico_sky_ripple.bin') previewAppOffset = offset;
}

const partitions = readFileSync(resolve(project, 'partitions.csv'), 'utf8')
    .split(/\r?\n/).map((line) => line.split(',').map((value) => value.trim()));
const [,,, uiOffset] = partitions.find(([name]) => name === 'ui_apps');
const [,,, metaOffset, metaSize] = partitions.find(([name]) => name === 'sysmeta');
const [,,, regionOffset, regionSize] = partitions.find(([name]) => name === 'nvs');
bootImages.set(uiOffset, join(build, 'ui_apps.bin'));

const previewName = 'Mosaico Preview';
// The fixture is only served to the emulator. Its SSID belongs to an open virtual AP.
const csv = join(runtime, 'preview-wifi.csv');
const nvs = join(runtime, 'preview-wifi.bin');
writeFileSync(csv, [
    'key,type,encoding,value',
    'shared,namespace,,',
    'wifi_ssid,data,string,' + previewName,
    'wifi_password,data,string,',
    '',
].join('\n'));
const generator = join(idf, 'components/nvs_flash/nvs_partition_generator/nvs_partition_gen.py');
const generate = spawnSync(python, [generator, 'generate', csv, nvs, metaSize], { stdio: 'inherit' });
if (generate.error) throw generate.error;
if (generate.status !== 0) throw new Error('Unable to create the preview Wi-Fi fixture');

const images = new Map();
const flashAt = {};
for (const [offset, image] of bootImages) {
    const name = 'water-' + offset + '.bin';
    flashAt[offset] = name;
    images.set('/wasm/fw/' + name, image);
}
const wifiImage = 'water-preview-wifi.bin';
images.set('/wasm/fw/' + wifiImage, nvs);

const manifest = {
    board: 'mosaico',
    flash_mb: 16,
    psram_mb: 16,
    console: 'both',
    files: { rom: 'esp32s31_rev0_rom.elf' },
    flash_at: flashAt,
};

const onlineFlash = { ...flashAt, [metaOffset]: wifiImage };
const previewFlash = { ...flashAt };
const regionPersistence = Boolean(previewAppOffset && existsSync(previewApp));
if (regionPersistence) {
    const filename = 'water-sim-application.bin';
    onlineFlash[previewAppOffset] = filename;
    previewFlash[previewAppOffset] = filename;
    images.set('/wasm/fw/' + filename, previewApp);
}

const regionSeed = regionPersistence ? { region_nvs_offset: regionOffset } : {};
const manifests = new Map([
    ['/wasm/fw/mosaico_sky_ripple.json', {
        ...manifest, ...regionSeed, wifi: 'ssid=' + previewName, flash_at: onlineFlash,
    }],
    ['/wasm/fw/mosaico_sky_ripple_offline.json', { ...manifest, ...regionSeed, flash_at: previewFlash }],
    ['/wasm/fw/demos.json', []],
]);
const types = {
    '.html': 'text/html', '.css': 'text/css', '.js': 'text/javascript',
    '.mjs': 'text/javascript', '.wasm': 'application/wasm', '.png': 'image/png',
};
const weatherNetwork = createWeatherNetwork();
const workerModule = fileURLToPath(new URL('./weather-worker.mjs', import.meta.url));
const regionModule = fileURLToPath(new URL('./region-state.mjs', import.meta.url));
const emuPaths = new Set(['/emu.js', '/emu-profile.js']);
const exec = promisify(execFile);

async function serveRegionSeed(url, res) {
    const lat = Number(url.searchParams.get('lat'));
    const lon = Number(url.searchParams.get('lon'));
    if (!isRegion(lat, lon)) {
        res.writeHead(400).end();
        return;
    }
    const blob = Buffer.alloc(8);
    blob.writeInt32LE(lat, 0);
    blob.writeInt32LE(lon, 4);
    let dir;
    try {
        dir = await mkdtemp(join(tmpdir(), 'mosaico-region-'));
        await writeFile(join(dir, 'seed.csv'), [
            'key,type,encoding,value', 'water_weather,namespace,,',
            'location,data,hex2bin,' + blob.toString('hex'), '',
        ].join('\n'));
        await exec(python, [generator, 'generate', 'seed.csv', 'seed.bin', regionSize], { cwd: dir });
        const image = await readFile(join(dir, 'seed.bin'));
        res.writeHead(200, { 'Content-Type': 'application/octet-stream' }).end(image);
    } catch {
        res.writeHead(500).end();
    } finally {
        if (dir) {
            await Promise.allSettled(['seed.csv', 'seed.bin'].map(name => unlink(join(dir, name))));
            await rmdir(dir).catch(() => {});
        }
    }
}

function regionEmulator(path) {
    const source = readFileSync(path, 'utf8');
    const receive = '  worker.onmessage = (ev) => {';
    const message = '    if (m.text !== undefined) {';
    const files = '      const nodeFiles = [];';
    if (![receive, message, files].every(marker => source.includes(marker))) {
        throw new Error('ESP32Sim page has changed; region restoration is unavailable');
    }
    return source.replace(receive, '  let regionStorage;\n' + receive)
        .replace(message, message + ' regionStorage?.handle(m.text);')
        .replace(files, [
            '      if (man.region_nvs_offset && !Object.hasOwn(man.flash_at ?? {}, man.region_nvs_offset)) {',
            "        const { createRegionStorage } = await import('./wasm/region-state.mjs');",
            '        regionStorage = createRegionStorage();',
            '        const image = await regionStorage.image();',
            "        if (image) files.push(['flash', image, parseInt(man.region_nvs_offset, 16)]);",
            '      }',
            files,
        ].join('\n'));
}

const workerPaths = new Set(['/wasm/worker.js', '/wasm/worker-profile.js']);
function weatherWorker(path) {
    const contents = readFileSync(path, 'utf8');
    const networkMarker = 'else if (m.netmon && wasm.esp32sim_netmon) wasm.esp32sim_netmon(emu);';
    if (!contents.includes(networkMarker) || !contents.includes('function drain() {')) {
        throw new Error('ESP32Sim worker has changed; weather relay injection is unavailable');
    }
    return "import { createWeatherRelay } from './weather-worker.mjs';\n" +
        'const weatherRelay = createWeatherRelay();\n' +
        contents.replace('function drain() {', 'function drain() {\n  weatherRelay.drain(wasm, emu, withBytes);')
            .replace("else if (m.op === 'create') {", "else if (m.op === 'create') {\n      weatherRelay.reset();")
            .replace(networkMarker, networkMarker + '\n      weatherRelay.enable(wasm, emu);');
}
createServer((req, res) => {
    const url = new URL(req.url, 'http://localhost');
    const { pathname } = url;
    res.setHeader('Cache-Control', 'no-store');
    if (pathname === bridgePath) {
        void serveWeather(req, res);
        return;
    }
    if (pathname === '/__weather_net') {
        void weatherNetwork(req, res);
        return;
    }
    if (pathname === '/__mosaico_region' && req.method === 'GET' && regionPersistence) {
        void serveRegionSeed(url, res);
        return;
    }
    if (pathname === '/wasm/region-state.mjs') {
        res.setHeader('Content-Type', 'text/javascript');
        createReadStream(regionModule).pipe(res);
        return;
    }
    if (pathname === '/wasm/weather-worker.mjs') {
        res.setHeader('Content-Type', 'text/javascript');
        createReadStream(workerModule).pipe(res);
        return;
    }
    if (manifests.has(pathname)) {
        res.setHeader('Content-Type', 'application/json');
        res.end(JSON.stringify(manifests.get(pathname)));
        return;
    }
    const asset = resolve(site, '.' + pathname);
    const file = images.get(pathname) ?? asset;
    if (!asset.startsWith(site + sep) || !existsSync(file)) {
        res.writeHead(404).end();
        return;
    }
    res.setHeader('Content-Type', types[extname(file)] ?? 'application/octet-stream');
    if (emuPaths.has(pathname)) {
        try {
            res.end(regionEmulator(file));
        } catch (error) {
            console.error(error.message);
            res.end(readFileSync(file));
        }
        return;
    }
    if (workerPaths.has(pathname)) {
        try {
            res.end(weatherWorker(file));
        } catch (error) {
            console.error(error.message);
            res.end(readFileSync(file));
        }
        return;
    }
    createReadStream(file).on('error', () => res.destroy()).pipe(res);
}).listen(port, '127.0.0.1', () => {
    console.log('http://127.0.0.1:' + port + '/run-profile.html?wasm&fw=mosaico_sky_ripple');
});
