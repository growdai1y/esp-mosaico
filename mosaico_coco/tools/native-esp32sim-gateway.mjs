import { readFileSync } from 'node:fs';
import { randomUUID } from 'node:crypto';
import { askOpenAI, askOpenAIText, createGateway } from '../server.mjs';

const apiKey = process.env.OPENAI_API_KEY || process.env.OPEN_API_KEY;
const model = process.env.COCO_MODEL || process.env.MOCO_MODEL || 'gpt-realtime-2.1-mini';
if (!apiKey) throw new Error('OpenAI API key is missing');

const samplePath = process.env.COCO_SIM_SAMPLE_WAV;
let sample;
if (samplePath) {
  const wav = readFileSync(samplePath);
  for (let offset = 12; offset + 8 <= wav.length;) {
    const size = wav.readUInt32LE(offset + 4);
    if (wav.toString('ascii', offset, offset + 4) === 'data') {
      sample = wav.subarray(offset + 8, offset + 8 + size);
      break;
    }
    offset += 8 + size + size % 2;
  }
  if (!sample?.length || sample.length % 2) throw new Error('Expected a 24 kHz mono PCM WAV');
}

let captured;
let latestPlayback;

async function handleMicrophone(req, res) {
  const playbackPath = req.url.startsWith('/sim/playback/');
  if (req.url !== '/sim/microphone' && !playbackPath) return false;
  const origin = req.headers.origin;
  if (origin !== 'http://127.0.0.1:8800' && origin !== 'http://localhost:8800') {
    res.writeHead(403).end();
    return true;
  }
  res.setHeader('Access-Control-Allow-Origin', origin);
  res.setHeader('Vary', 'Origin');
  res.setHeader('Cache-Control', 'no-store');
  if (playbackPath) {
    const reply = latestPlayback;
    const path = reply && `/sim/playback/${reply.id}`;
    if (req.method === 'POST' && reply?.delivered &&
        (req.url === `${path}/ended` || req.url === `${path}/failed`)) {
      res.writeHead(204).end();
      reply.finish(req.url === `${path}/ended`);
      return true;
    }
    if (req.method !== 'GET' || !reply || req.url !== `${path}/audio` || reply.claimed) {
      res.writeHead(404).end();
      return true;
    }
    reply.claimed = true;
    res.once('close', () => {
      if (!reply.delivered) reply.claimed = false;
    });
    const timeout = setTimeout(() => reply.complete(null), 65000);
    try {
      const audio = await reply.ready;
      if (res.destroyed) return true;
      if (!audio) res.writeHead(204).end();
      else {
        reply.delivered = true;
        res.writeHead(200, { 'Content-Type': 'application/octet-stream',
          'Content-Length': audio.length }).end(audio);
        console.log(`Sent continuous simulator reply audio (${audio.length} PCM bytes)`);
      }
    } finally {
      clearTimeout(timeout);
      if (!reply.delivered && latestPlayback === reply) latestPlayback = undefined;
    }
    return true;
  }
  if (req.method === 'OPTIONS') {
    res.writeHead(204, { 'Access-Control-Allow-Methods': 'POST',
      'Access-Control-Allow-Headers': 'Content-Type' }).end();
    return true;
  }

  const length = Number(req.headers['content-length']);
  if (req.method !== 'POST' || req.headers['content-type'] !== 'application/octet-stream' ||
      !Number.isInteger(length) || length < 12000 || length > 384000 || length % 2) {
    res.writeHead(400, { Connection: 'close' }).end();
    return true;
  }
  try {
    const chunks = [];
    for await (const chunk of req) chunks.push(chunk);
    const pcm = Buffer.concat(chunks);
    if (pcm.length !== length || !pcm.some(byte => byte !== 0)) {
      res.writeHead(422).end();
      return true;
    }
    latestPlayback?.complete(null);
    latestPlayback?.finish(false);
    const { promise, resolve } = Promise.withResolvers();
    const { promise: finished, resolve: finish } = Promise.withResolvers();
    const playback = { id: randomUUID(), ready: promise, complete: resolve, finished, finish,
      claimed: false, delivered: false };
    latestPlayback = playback;
    captured = { pcm, expires: Date.now() + 10000, playback };
    res.writeHead(201, { 'Content-Type': 'text/plain; charset=utf-8' }).end(playback.id);
  } catch {
    if (!res.destroyed) res.writeHead(400).end();
  }
  return true;
}

createGateway('moco-sim-test-token', async (pcm, signal, conversation, onExpression) => {
  const microphone = captured;
  captured = undefined;
  if (microphone && Date.now() < microphone.expires) {
    console.log(`Using PC microphone audio (${microphone.pcm.length} PCM bytes)`);
    const { playback } = microphone;
    let reply = null;
    try {
      reply = await askOpenAI(microphone.pcm, apiKey, model, signal, conversation, onExpression);
      if (reply && playback.claimed) {
        const timeout = setTimeout(() => playback.finish(false), Math.min(63000, reply.length / 48 + 5000));
        const hostPlayback = playback.finished.finally(() => {
          clearTimeout(timeout);
          if (latestPlayback === playback) latestPlayback = undefined;
        });
        return { hostPlayback };
      }
      return reply;
    } finally {
      playback.complete(reply);
    }
  }
  microphone?.playback.complete(null);
  if (pcm.every(byte => byte === 0)) {
    if (!sample) return null;
    console.log('Using the configured test sample audio');
    pcm = sample;
  }
  return askOpenAI(pcm, apiKey, model, signal, conversation, onExpression);
}, (prompt, signal, conversation, onExpression) => askOpenAIText(prompt, apiKey, model, signal, conversation, onExpression), handleMicrophone)
  .listen(8789, '127.0.0.1', () => console.log('Native simulator gateway is listening'));
