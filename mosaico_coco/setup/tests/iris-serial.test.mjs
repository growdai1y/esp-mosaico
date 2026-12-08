import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {encodeFrame, decodeFrame, RecordDecoder, IrisSerial} from '../iris-serial.mjs';

test('wire encoding matches the reference Python host including COBS block boundaries', () => {
  const vectors = JSON.parse(readFileSync(new URL('./iris-vectors.json', import.meta.url), 'utf8'));
  for (const vector of vectors) {
    const payload = Uint8Array.from(Buffer.from(vector.payload, 'hex'));
    assert.equal(Buffer.from(encodeFrame({type: 0x10, session: 123, request: 7, sequence: 3, payload})).toString('hex'), vector.wire);
    assert.deepEqual(decodeFrame(Buffer.from(vector.wire, 'hex')).payload, payload);
  }
});

test('frame roundtrip includes binary zeroes and rejects CRC corruption', () => {
  const frame = {type: 0x10, session: 123, request: 7, sequence: 3, payload: Uint8Array.of(0, 1, 255, 0)};
  const wire = encodeFrame(frame);
  assert.deepEqual(decodeFrame(wire), {channel: 0, flags: 0, stream: 0, ...frame});
  wire[wire.length - 3] ^= 1;
  assert.throws(() => decodeFrame(wire));
});
test('maximum frame and malformed envelope bounds', () => {
  assert.equal(decodeFrame(encodeFrame({type: 3, payload: new Uint8Array(4000).fill(255)})).payload.length, 4000);
  assert.throws(() => encodeFrame({type: 3, payload: new Uint8Array(4001)}));
  assert.throws(() => decodeFrame(Uint8Array.of(0, 0)));
});
test('fragmented records ignore logs, corruption and oversized lines', () => {
  const frame = {type: 4, session: 11, request: 6, payload: Uint8Array.of(9)};
  const line = '@iris/0.2 ' + Buffer.from(encodeFrame(frame)).toString('base64') + '\r\n';
  const found = []; const parser = new RecordDecoder(f => found.push(f));
  for (const part of ['boot log\r\n', 'x'.repeat(6000) + '\n', '@iris/0.2 !!!\n', line.slice(0, 9), line.slice(9)]) parser.push(new TextEncoder().encode(part));
  assert.equal(found.length, 1); assert.equal(found[0].request, 6);
});

// Emulates only the Web Serial stream boundary, not the client's protocol.
function device({auth = 1, stale = false, silent = false, delayPong = false, legacy = false} = {}) {
  let controller, input = '', boot = 12n, session = 42, authenticated = false;
  const send = f => controller.enqueue(new TextEncoder().encode('@iris/0.2 ' + Buffer.from(encodeFrame(f)).toString('base64') + '\r\n'));
  function hello() {
    const tlv = (tag, bytes) => [tag, bytes.length, 0, ...bytes];
    const bootBytes = new Uint8Array(8); new DataView(bootBytes.buffer).setBigUint64(0, boot, true);
    send({type: 1, session, payload: Uint8Array.from([...tlv(1, new Uint8Array(16).fill(1)), ...tlv(2, bootBytes), ...tlv(5, [0,0,2,0,0,0,0,0]), ...tlv(9, new TextEncoder().encode('mosaico_coco')), ...tlv(0x17, [0])])});
  }
  const port = {closed: false, signals: [], reopens: 0,
    async open() { this.readable = new ReadableStream({start(c) {controller = c;}});
      this.writable = new WritableStream({write(bytes) {
        input += new TextDecoder().decode(bytes);
        while (input.includes('\n')) {
          const end = input.indexOf('\n'); const line = input.slice(0, end).trim(); input = input.slice(end + 1);
          if (silent) continue;
          if (line === 'iris hello') {
            hello();
          } else if (line.startsWith('iris @')) {
            const f = decodeFrame(Buffer.from(line.slice(6), 'base64'));
            if (f.type === 2 && f.flags & 32) {session++; port.reopens++; authenticated = false; hello();}
            else if (f.type === 2 && !authenticated) {authenticated = true; send({type: 0x16, session, payload: Uint8Array.of(auth)});}
            if (f.type === 3) {
              if (delayPong) port.pong = () => send({type: 4, session, request: f.request});
              else send({type: 4, session, request: f.request});
            }
            if (f.type === 0x10) {
              if (legacy && f.payload[2] === 0x12) {
                const payload = Uint8Array.of(5, 1, 0, 0, 0, 0x10, 0, 0);
                send({type: 0x7f, flags: 3, session, request: f.request, payload});
                continue;
              }
              const payload = new Uint8Array(13); payload.set(f.payload.slice(0, 4)); payload[8] = 1; payload[12] = 1;
              if (stale) send({type: 0x11, session: 41, request: f.request, payload});
              send({type: 0x11, session, request: f.request, payload});
            }
          }
        }
      }});
    }, async setSignals(s) {this.signals.push(s);}, async close() {this.closed = true;},
    unplug() {controller.error(new Error('removed'));},
  }; return port;
}
test('auth admission then correlated RPC ignores stale session', async () => {
  const port = device({stale: true}); const client = new IrisSerial({timeout: 100, heartbeat: 10000});
  const identity = await client.connect(port);
  assert.equal(identity.bootId, '000000000000000c');
  assert.deepEqual(await client.rpc(0x10, new Uint8Array()), Uint8Array.of(1));
  await client.disconnect(); assert.equal(port.closed, true);
  assert.ok(port.signals.every(s => !s.requestToSend));
});
test('fresh session is negotiated on connect and reconnect', async () => {
  const port = device();
  for (let i = 0; i < 2; i++) {
    const client = new IrisSerial({timeout: 60}); await client.connect(port);
    assert.ok(port.reopens > i); await client.rpc(0x10, new Uint8Array()); await client.disconnect();
  }
});
test('older firmware returns a correlated method-not-found error for Telegram status', async () => {
  const client = new IrisSerial({timeout: 100});
  await client.connect(device({legacy: true}));
  try {
    await assert.rejects(client.rpc(0x12, new Uint8Array()), {code: 0x105});
    assert.deepEqual(await client.rpc(0x10, new Uint8Array()), Uint8Array.of(1));
  } finally {await client.disconnect();}
});
test('concurrent disconnects share one teardown and cannot close the next connection', async () => {
  const port = device(); const client = new IrisSerial({timeout: 60}); await client.connect(port);
  const first = client.disconnect(), second = client.disconnect();
  assert.equal(first, second);
  await Promise.all([first, second]);
  await client.connect(port); assert.equal(client.connected, true); await client.disconnect();
});
test('pending ping does not reject a user RPC', async () => {
  const port = device({delayPong: true}); const client = new IrisSerial({timeout: 100});
  await client.connect(port); const ping = client.ping();
  await new Promise(r => setTimeout(r, 0));
  const rpc = client.rpc(0x10, new Uint8Array());
  port.pong(); await ping; assert.deepEqual(await rpc, Uint8Array.of(1)); await client.disconnect();
});
test('rejected authentication and wrong port close cleanly', async () => {
  for (const options of [{auth: 0}, {silent: true}]) {
    const port = device(options); const client = new IrisSerial({timeout: 20});
    await assert.rejects(client.connect(port)); assert.equal(port.closed, true);
  }
});
test('unplug rejects pending operations and reports loss', async () => {
  const port = device(); let lost = false;
  const client = new IrisSerial({timeout: 40, onDisconnect: () => {lost = true;}});
  await client.connect(port); port.unplug();
  await new Promise(r => setTimeout(r, 5));
  assert.equal(lost, true); await assert.rejects(client.rpc(0x10, new Uint8Array()));
  await client.disconnect();
});
