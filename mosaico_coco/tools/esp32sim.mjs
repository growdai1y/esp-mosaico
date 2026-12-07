import { createConnection } from 'node:net';
import { createServer } from 'node:http';
import { once } from 'node:events';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { askOpenAI, createGateway } from '../server.mjs';

const host = '127.0.0.1';
const port = Number(process.env.COCO_SIM_PORT ?? 8788);
const origin = 'http://' + host + ':' + port;
const apiKey = process.env.OPENAI_API_KEY || process.env.OPEN_API_KEY;
if (!apiKey) throw new Error('Set OPENAI_API_KEY in .env before running the simulator.');
const model = process.env.COCO_MODEL || process.env.MOCO_MODEL || 'gpt-realtime-2.1-mini';
const assets = process.env.COCO_SIM_BUILD ?? 'build/sim';
const rom = process.env.COCO_SIM_ROM ??
  'C:/dev/esp-mosaico/tools/tools/esp-rom-elfs/20260528/esp32s31_rev0_rom.elf';
const page = readFileSync(new URL('./esp32sim.html', import.meta.url));
const decoder = new TextDecoder();
let serial = '';
let status = '부팅 중';
let ready = false;
let request;
let audio;
let answerText = '';
let audioVersion = 0;
let releaseAt = 0;

const { instance } = await WebAssembly.instantiate(
  readFileSync('build/esp32sim/esp32sim.wasm'),
  { env: { host_jit_compile: () => 0, host_jit_release: () => {}, host_log: () => {} } },
);
const w = instance.exports;
const memory = () => new Uint8Array(w.memory.buffer);
function pass(value, callback) {
  const bytes = typeof value === 'string' ? Buffer.from(value) : value;
  const ptr = w.esp32sim_alloc(bytes.length);
  memory().set(bytes, ptr);
  try {
    return callback(ptr, bytes.length);
  } finally {
    w.esp32sim_free(ptr, bytes.length);
  }
}
const emu = pass('mosaico', (p, n) => w.esp32sim_new(p, n, 16, 32));
if (!emu) throw new Error('Could not create the ESP-Mosaico machine.');
const files = [rom, ...['bootloader.bin', 'partition-table.bin', 'mosaico_coco.bin'].map(name => join(assets, name))];
for (const [kind, file] of files.entries()) {
  if (pass(readFileSync(file), (p, n) => w.esp32sim_load(emu, kind, p, n)) !== 0) {
    throw new Error('Could not load ' + file);
  }
}
if (pass('ssid=MocoSim,chan=6,psk=moco-sim-wifi', (p, n) => w.esp32sim_wifi(emu, p, n)) !== 0 ||
    w.esp32sim_nat_relay(emu, 1) !== 0) {
  throw new Error('Could not configure the simulator Wi-Fi.');
}

function wav(pcm) {
  const header = Buffer.from('524946460000000057415645666d74201000000001000100c05d000080bb0000020010006461746100000000', 'hex');
  header.writeUInt32LE(36 + pcm.length, 4);
  header.writeUInt32LE(pcm.length, 40);
  return Buffer.concat([header, pcm]);
}

const gateway = createGateway('moco-sim-test-token', async (_guestPcm, signal, conversation) => {
  if (!request || !conversation) throw new Error('The simulator did not provide an active conversation.');
  // The WASM board has no host mic input. Substitute the user's PCM at the gateway
  // only after the emulated firmware records and sends its own /voice request.
  status = 'OpenAI 응답 대기 중';
  try {
    const previous = conversation.turns.at(-1);
    const reply = await askOpenAI(request.input, apiKey, model, signal, conversation);
    audio = wav(reply);
    const latest = conversation.turns.at(-1);
    answerText = latest !== previous ? latest?.assistant ?? '' : '';
    return reply;
  } catch (error) {
    status = '음성 요청 실패 · ' + error.message;
    request = undefined;
    throw error;
  }
});
gateway.keepAliveTimeout = 60_000;
gateway.listen(0, host);
await once(gateway, 'listening');

const flows = new Map(), events = [];
function emit(kind,id,arg=0,bytes) {events.push({kind,id,arg,bytes});}
function drainNat() {
  const n=w.esp32sim_nat_take(emu), p=w.esp32sim_nat_ptr(emu);
  const records=Buffer.from(memory().subarray(p,p+n));
  for(let i=0;i<n;) {
    const op=records.readUInt8(i), port=records.readUInt16LE(i+2);
    const id=records.readUInt32LE(i+4), len=records.readUInt32LE(i+8);
    const data=records.subarray(i+12,i+12+len);
    i+=12+((len+3)&~3);
    if(op===1) {
      if(port!==8787 || data.join('.')!=='10.0.2.2') {emit(2,id,3);continue;}
      const sock=createConnection(gateway.address().port,'127.0.0.1');
      flows.set(id,sock);
      sock.on('connect',()=>emit(1,id,65536));
      sock.on('error',()=>emit(5,id));
      sock.on('end',()=>emit(4,id));
      sock.on('data',b=>emit(3,id,0,b));
    } else if(op===2) {
      flows.get(id)?.write(data,()=>emit(6,id,data.length));
    } else if(op===3) flows.get(id)?.end();
    else if(op===4) flows.get(id)?.destroy();
  }
  const blocked = new Set();
  for(const e of events.splice(0)) {
    if (blocked.has(e.id)) { events.push(e); continue; }
    if(e.bytes) {
      const used=pass(e.bytes,(p,n)=>w.esp32sim_nat_event(emu,e.kind,e.id,e.arg,p,n));
      if(used<e.bytes.length) { emit(e.kind,e.id,e.arg,e.bytes.subarray(used)); blocked.add(e.id); }
    } else w.esp32sim_nat_event(emu,e.kind,e.id,e.arg,0,0);
  }
}

function button(pressed) {
  pass(JSON.stringify({ t: 'btn', pin: 7, v: Number(pressed) }), (p, n) => w.esp32sim_in_text(emu, p, n));
}

const fixtures = ['first', 'second'].map(name => {
  try {
    const file = readFileSync('build/context-' + name + '.wav');
    for (let i = 12; i + 8 <= file.length;) {
      const size = file.readUInt32LE(i + 4);
      if (file.toString('ascii', i, i + 4) === 'data') return file.subarray(i + 8, i + 8 + size);
      i += 8 + size + size % 2;
    }
  } catch (error) {
    if (error.code !== 'ENOENT') throw error;
  }
  return undefined;
});

const app = createServer(async (req, res) => {
  if (req.method === 'GET' && req.url === '/') {
    res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8' }).end(page);
  } else if (req.method === 'GET' && req.url === '/state') {
    res.writeHead(200, { 'Content-Type': 'application/json', 'Cache-Control': 'no-store' })
      .end(JSON.stringify({ status, ready, serial, audioVersion, answerText, examples: fixtures.every(Boolean) }));
  } else if (req.method === 'GET' && /^\/audio\?v=\d+$/.test(req.url) && audio) {
    res.writeHead(200, { 'Content-Type': 'audio/wav', 'Cache-Control': 'no-store' }).end(audio);
  } else if (req.method === 'POST' && ['/voice', '/text', '/example/0', '/example/1'].includes(req.url)) {
    if (req.headers.origin !== origin) { res.writeHead(403).end(); return; }
    if (!ready || request) { res.writeHead(409).end(); return; }
    const isText = req.url === '/text';
    let input;
    if (isText || req.url === '/voice') {
      const length = Number(req.headers['content-length']);
      if (!Number.isInteger(length) || length < (isText ? 1 : 12_000) ||
          length > (isText ? 8000 : 384_000) || (!isText && length % 2)) {
        res.writeHead(400, { Connection: 'close' }).end();
        return;
      }
      const chunks = [];
      try {
        for await (const chunk of req) chunks.push(chunk);
      } catch {
        res.destroy();
        return;
      }
      const body = Buffer.concat(chunks);
      if (body.length !== length) { res.writeHead(400).end(); return; }
      input = isText ? body.toString('utf8').trim() : body;
      if (!input.length) { res.writeHead(400).end(); return; }
    } else input = fixtures[Number(req.url.at(-1))];
    if (!input) { res.writeHead(404).end(); return; }
    if (!ready || request) { res.writeHead(409).end(); return; }
    request = { input, started: Date.now() };
    ready = false;
    status = '가상 AI 버튼 누름';
    releaseAt = w.esp32sim_cycles(emu) + w.esp32sim_cpu_hz(emu) * 0.5;
    button(true);
    res.writeHead(202).end();
  } else {
    res.writeHead(404).end();
  }
});
app.listen(port, host);
await once(app, 'listening');
console.log('ESP-Mosaico simulator: ' + origin);

w.esp32sim_set_jit(emu, 0);
if (w.esp32sim_boot(emu, 0) !== 0) throw new Error('Could not boot the ESP32-S31 firmware.');
let lastStatusOffset = 0;
const statusAtOffset = new Set();
let serialTail = '';
const timer = setInterval(() => {
  if (releaseAt && w.esp32sim_cycles(emu) >= releaseAt) {
    button(false);
    releaseAt = 0;
  }
  if (w.esp32sim_run(emu, 4_000_000, Date.now()) !== 0) {
    status = '펌웨어 실행 중단';
    ready = false;
    clearInterval(timer);
    return;
  }
  for (let i = 0, count = w.esp32sim_out_take(emu); i < count; i++) {
    if (w.esp32sim_out_kind(emu, i) !== 1) continue;
    const p = w.esp32sim_out_ptr(emu, i);
    const n = w.esp32sim_out_len(emu, i);
    const event = JSON.parse(decoder.decode(memory().subarray(p, p + n)));
    if (event.t === 'serial') serialTail += event.data;
  }
  const newline = serialTail.lastIndexOf('\n');
  if (newline >= 0) {
    const lines = serialTail.slice(0, newline + 1);
    serialTail = serialTail.slice(newline + 1);
    serial = (serial + lines).slice(-20_000);
    for (const line of lines.split('\n')) {
      const match = /\((\d+)\) mosaico_coco: (.*)/.exec(line);
      if (!match || Number(match[1]) < lastStatusOffset) continue;
      if (Number(match[1]) > lastStatusOffset) {
        lastStatusOffset = Number(match[1]);
        statusAtOffset.clear();
      }
      const event = match[2];
      if (statusAtOffset.has(event)) continue;
      statusAtOffset.add(event);
      if (event.includes('Playing AI-generated voice')) {
        status = '가상 스피커 재생 중';
        audioVersion++;
      } else if (event.includes('Hold the AI button to speak')) {
        status = 'AI 버튼 대기 중';
        ready = true;
        request = undefined;
      } else if (event.includes('Recording')) {
        status = '펌웨어 녹음 중';
      } else if (event.includes('failed') || event.includes('interrupted')) {
        status = event;
      }
    }
  }
  if (request && Date.now() - request.started > 75_000) {
    request = undefined;
    ready = true;
    status = '응답 시간 초과';
  }
  drainNat();
}, 4);
