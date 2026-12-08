import { createServer } from 'node:http';
import { randomUUID } from 'node:crypto';
import { readFile, writeFile, rename, unlink } from 'node:fs/promises';

const simulatorPid = Number(process.argv[2]);
if (!Number.isInteger(simulatorPid) || simulatorPid <= 0) process.exit(2);
let recording;
const origins = new Set(['http://127.0.0.1:8800', 'http://localhost:8800']);

async function simulatorStorage(req, res) {
  const scope = req.headers['x-coco-sim-storage'];
  const chat = req.url === '/sim/chat-history';
  const voice = req.url === '/sim/voice-language';
  if (req.headers.origin || (chat ? !/^[0-9a-f]{16}$/.test(scope ?? '') : scope !== 'device')) {
    return res.writeHead(403).end();
  }
  const file = new URL(chat ? `../build/native-esp32sim/chat-history-${scope}.bin`
                            : voice ? '../build/native-esp32sim/voice-language.bin'
                                    : '../build/native-esp32sim/city.bin', import.meta.url);
  if (req.method === 'GET') {
    try {
      const data = await readFile(file);
      return res.writeHead(200, { 'Content-Type': 'application/octet-stream', 'Content-Length': data.length }).end(data);
    } catch (error) {
      return res.writeHead(error.code === 'ENOENT' ? 404 : 500).end();
    }
  }
  const length = Number(req.headers['content-length']);
  const limit = chat ? 10240 : voice ? 1 : 512;
  if (req.method !== 'POST' || req.headers['content-type'] !== 'application/octet-stream' ||
      !Number.isInteger(length) || length <= 0 || length > limit) return res.writeHead(400).end();
  const temporary = new URL(file.href + '.' + randomUUID() + '.tmp');
  try {
    const chunks = [];
    for await (const chunk of req) chunks.push(chunk);
    const data = Buffer.concat(chunks);
    if (data.length !== length) return res.writeHead(400).end();
    await writeFile(temporary, data, { flag: 'wx', mode: 0o600 });
    await rename(temporary, file);
    res.writeHead(204).end();
  } catch {
    if (!res.destroyed) res.writeHead(500).end();
  } finally {
    await unlink(temporary).catch(() => {});
  }
}

createServer({ requestTimeout: 5000 }, async (req, res) => {
  res.setHeader('Cache-Control', 'no-store');
  if (req.url === '/sim/clock') {
    if (req.method !== 'GET' || req.headers.origin || req.headers['x-coco-sim-storage'] !== 'device') {
      return res.writeHead(403).end();
    }
    const milliseconds = Buffer.alloc(8);
    milliseconds.writeBigUInt64LE(process.hrtime.bigint() / 1000000n);
    return res.writeHead(200, { 'Content-Type': 'application/octet-stream',
      'Content-Length': milliseconds.length }).end(milliseconds);
  }
  if (req.url === '/sim/city' || req.url === '/sim/chat-history' || req.url === '/sim/voice-language') {
    return simulatorStorage(req, res);
  }
  if (req.url !== '/sim/microphone') return res.writeHead(404).end();
  if (req.method === 'GET' && !req.headers.origin && req.headers['x-coco-sim-pcm'] === '1') {
    const pcm = recording?.expires > Date.now() ? recording.pcm : null;
    recording = null;
    if (!pcm) return res.writeHead(204).end();
    return res.writeHead(200, { 'Content-Type': 'application/octet-stream', 'Content-Length': pcm.length }).end(pcm);
  }
  const origin = req.headers.origin;
  if (!origins.has(origin)) return res.writeHead(403).end();
  res.setHeader('Access-Control-Allow-Origin', origin);
  res.setHeader('Vary', 'Origin');
  if (req.method === 'OPTIONS') {
    return res.writeHead(204, { 'Access-Control-Allow-Methods': 'POST',
      'Access-Control-Allow-Headers': 'Content-Type' }).end();
  }
  const length = Number(req.headers['content-length']);
  if (req.method !== 'POST' || req.headers['content-type'] !== 'application/octet-stream' ||
      !Number.isInteger(length) || length < 12000 || length > 384000 || length % 2) {
    return res.writeHead(400).end();
  }
  try {
    const chunks = [];
    for await (const chunk of req) chunks.push(chunk);
    const pcm = Buffer.concat(chunks);
    if (pcm.length !== length) return res.writeHead(400).end();
    recording = { pcm, expires: Date.now() + 12000 };
    res.writeHead(201).end();
  } catch {
    if (!res.destroyed) res.writeHead(400).end();
  }
}).listen(8789, '127.0.0.1');

setInterval(() => {
  if (recording?.expires <= Date.now()) recording = null;
  try { process.kill(simulatorPid, 0); } catch { process.exit(); }
}, 500).unref();
