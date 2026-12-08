// ESP-Iris 0.2 control-only client. No data port, telemetry or key readback.
const text = new TextEncoder();
const hex = bytes => Array.from(bytes, b => b.toString(16).padStart(2, '0')).join('');
const view = bytes => new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
function crc32(bytes) {
  let crc = 0xffffffff;
  for (const b of bytes) { crc ^= b; for (let i = 0; i < 8; i++) crc = (crc >>> 1) ^ ((crc & 1) ? 0xedb88320 : 0); }
  return (crc ^ 0xffffffff) >>> 0;
}
function cobsEncode(bytes) {
  const out = [0]; let pos = 0, code = 1;
  for (const byte of bytes) {
    if (!byte) { out[pos] = code; pos = out.length; out.push(0); code = 1; }
    else {out.push(byte); if (++code === 255) {out[pos] = code; pos = out.length; out.push(0); code = 1;}}
  }
  out[pos] = code; out.push(0); return Uint8Array.from(out);
}
function cobsDecode(bytes) {
  const out = [];
  for (let i = 0; i < bytes.length;) {
    const code = bytes[i++]; if (!code || i + code - 1 > bytes.length) throw Error('Invalid COBS');
    for (let n = 1; n < code; n++) {if (!bytes[i]) throw Error('Invalid COBS'); out.push(bytes[i++]);}
    if (code < 255 && i < bytes.length) out.push(0);
  }
  return Uint8Array.from(out);
}
export function encodeFrame({channel = 0, type, flags = 0, session = 0, request = 0, stream = 0, sequence = 0, payload = new Uint8Array()}) {
  if (payload.length > 4000) throw Error('Payload too large');
  const bytes = new Uint8Array(36 + payload.length), d = view(bytes);
  bytes.set([73, 82, 73, 83, 2, 32, channel, type]); d.setUint16(8, flags, true);
  for (const [offset, value] of [[12, session], [16, request], [20, stream], [24, sequence], [28, payload.length]]) d.setUint32(offset, value, true);
  bytes.set(payload, 32); d.setUint32(bytes.length - 4, crc32(bytes.subarray(0, -4)), true);
  const result = cobsEncode(bytes); bytes.fill(0); return result;
}
export function decodeFrame(wire) {
  if (wire.length < 2 || wire.length > 4096 || wire.at(-1) !== 0) throw Error('Invalid frame length');
  const bytes = cobsDecode(wire.subarray(0, -1));
  if (bytes.length < 36) throw Error('Short header');
  const d = view(bytes), size = d.getUint32(28, true);
  if (hex(bytes.subarray(0, 6)) !== '495249530220' || bytes[6] > 9 || d.getUint16(10, true) || size > 4000 || bytes.length !== size + 36) throw Error('Invalid header');
  if (d.getUint32(bytes.length - 4, true) !== crc32(bytes.subarray(0, -4))) throw Error('CRC mismatch');
  return {channel: bytes[6], type: bytes[7], flags: d.getUint16(8, true), session: d.getUint32(12, true), request: d.getUint32(16, true), stream: d.getUint32(20, true), sequence: d.getUint32(24, true), payload: bytes.slice(32, -4)};
}
export class RecordDecoder {
  constructor(onFrame) {this.onFrame = onFrame; this.line = ''; this.overflow = false;}
  push(bytes) {
    for (const b of bytes) {
      if (b === 10 || b === 13) {
        const line = this.line; this.line = '';
        if (!this.overflow && line.startsWith('@iris/0.2 ')) {
          const b64 = line.slice(10);
          try {
            if (!/^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$/.test(b64)) throw Error('Base64');
            const binary = atob(b64); if (btoa(binary) !== b64) throw Error('Base64');
            this.onFrame(decodeFrame(Uint8Array.from(binary, c => c.charCodeAt(0))));
          } catch { /* Do not retain or log raw console data. */ }
        }
        this.overflow = false;
      } else if (!this.overflow) {
        if (this.line.length >= 5474) {this.line = ''; this.overflow = true;}
        else this.line += String.fromCharCode(b);
      }
    }
  }
}
function identity(frame) {
  const tags = new Map(), p = frame.payload;
  for (let i = 0; i < p.length;) {
    if (i + 3 > p.length) throw Error('Invalid identity');
    const size = view(p).getUint16(i + 1, true), tag = p[i]; i += 3;
    if (i + size > p.length || tags.has(tag)) throw Error('Invalid identity');
    tags.set(tag, p.slice(i, i + size)); i += size;
  }
  if (tags.get(1)?.length !== 16 || tags.get(2)?.length !== 8 || tags.get(0x17)?.length !== 1 || tags.get(0x17)[0] !== 0 || !frame.session) throw Error('Select the Coco control port.');
  if (new TextDecoder().decode(tags.get(9)) !== 'mosaico_coco') throw Error('Run Coco and reconnect. Setup is unavailable in Vibe Mode.');
  if (tags.get(5)?.length !== 8) throw Error('Could not read firmware capabilities.');
  return {deviceId: hex(tags.get(1)), bootId: view(tags.get(2)).getBigUint64(0, true).toString(16).padStart(16, '0'), capabilities: view(tags.get(5)).getBigUint64(0, true)};
}
export class IrisSerial {
  constructor({timeout = 5000, heartbeat = 0, onDisconnect = () => {}} = {}) {
    this.timeout = timeout; this.heartbeat = heartbeat; this.onDisconnect = onDisconnect;
    this.pending = new Map(); this.sequence = 0; this.request = 0; this.connected = false;
    this.parser = new RecordDecoder(f => this.receive(f));
  }
  wait(key) {
    const waiting = new Promise((resolve, reject) => {
      const timer = setTimeout(() => {this.pending.delete(key); reject(Error('Response timed out. Check the selected port and disconnect other USB tools.'));}, this.timeout);
      this.pending.set(key, {resolve, reject, timer});
    });
    waiting.catch(() => {}); return waiting;
  }
  deliver(key, frame) {
    const pending = this.pending.get(key); if (!pending) return;
    clearTimeout(pending.timer); this.pending.delete(key); pending.resolve(frame);
  }
  receive(frame) {
    if (frame.channel !== 0) return;
    if (frame.type === 1 && this.pending.has('hello')) {this.deliver('hello', frame); return;}
    if (frame.type === 1 && this.connected && frame.session !== this.session) {this.fail(Error('The device restarted. Reconnect USB.')); return;}
    if (frame.session !== this.session) return;
    if (frame.type === 0x16) this.deliver('auth', frame);
    else if ([0x11, 0x7f, 4].includes(frame.type)) this.deliver(frame.request, frame);
  }
  async write(bytes) {
    if (!this.writer) throw Error('USB is not connected.');
    // Calls are serialized at the operation layer. Heartbeats skip active RPCs.
    await this.writer.write(bytes);
  }
  async send(type, payload = new Uint8Array(), request = 0, flags = 0) {
    const wire = encodeFrame({type, payload, request, flags, session: this.session, sequence: this.sequence++});
    let record;
    try {record = text.encode('iris @' + btoa(String.fromCharCode(...wire)) + '\r\n'); await this.write(record);}
    finally {wire.fill(0); record?.fill(0);}
  }
  async readLoop() {
    try {
      while (true) {const {value, done} = await this.reader.read(); if (done) break; this.parser.push(value);}
      if (!this.closing) this.fail(Error('USB connection lost. Reconnect and check key status.'));
    } catch {if (!this.closing) this.fail(Error('USB connection lost. Reconnect and check key status.'));}
  }
  fail(error) {
    const notify = this.connected; this.connected = false; clearInterval(this.timer);
    for (const p of this.pending.values()) {clearTimeout(p.timer); p.reject(error);}
    this.pending.clear(); if (notify && !this.closing) this.onDisconnect(error);
  }
  async connect(port) {
    if (this.port) throw Error('A connection is already in progress.');
    this.port = port; this.closing = false; this.session = 0;
    this.sequence = 0; this.request = 0; this.parser = new RecordDecoder(f => this.receive(f));
    try {
      await port.open({baudRate: 115200, bufferSize: 16384});
      // DTR opens console delivery. Never toggle RTS/reset/download combinations.
      await port.setSignals({dataTerminalReady: true, requestToSend: false});
      this.reader = port.readable.getReader(); this.writer = port.writable.getWriter();
      this.reading = this.readLoop();
      const helloWait = this.wait('hello'); await this.write(text.encode('iris hello\r\n'));
      const hello = await helloWait; const device = identity(hello); this.session = hello.session;
      if (!(device.capabilities & (1n << 17n))) throw Error('Coco firmware with session reconnect support is required.');
      const owner = crypto.getRandomValues(new Uint8Array(17)); owner[0] = 0; this.owner = owner;
      const renewed = this.wait('hello'); await this.send(2, owner, 0, 32);
      const fresh = await renewed, freshDevice = identity(fresh);
      if (fresh.session === this.session || freshDevice.deviceId !== device.deviceId || freshDevice.bootId !== device.bootId) throw Error('Device identity changed during USB reconnect.');
      this.session = fresh.session; this.sequence = 0; this.request = 0;
      const authWait = this.wait('auth'); await this.send(2, owner);
      const auth = await authWait;
      if (auth.payload.length !== 1 || auth.payload[0] !== 1) throw Error('Could not claim USB ownership. Close other Mosaico tools.');
      this.connected = true;
      // An admitted Iris control owner has no idle expiry (protocol P04).
      if (this.heartbeat) this.timer = setInterval(() => {if (!this.busy && this.connected) this.ping().catch(error => this.fail(error));}, this.heartbeat);
      return device;
    } catch (error) {await this.disconnect(); throw error;}
  }
  async exchange(type, payload, expected) {
    if (!this.connected) throw Error('USB is not connected.');
    const request = ++this.request;
    const response = this.wait(request);
    // Attach immediately: an unplug during write must not create an unhandled rejection.
    response.catch(() => {});
    try {
      await this.send(type, payload, request); const frame = await response;
      if (frame.type === 0x7f && frame.payload.length === 8 && frame.payload[4] === 0 && frame.payload[5] === type) {
        const error = Error('The device rejected the request. Check your Coco firmware version.');
        error.code = view(frame.payload).getInt32(0, true);
        throw error;
      }
      if (frame.type !== expected) throw Error('The device rejected the request. Check your Coco firmware version.');
      return frame.payload;
    } finally { /* Requests are correlated; PING may coexist with one RPC. */ }
  }
  async ping() {await this.exchange(3, new Uint8Array(), 4);}
  async rpc(method, body) {
    if (body.length > 1024) throw Error('The key is too long.');
    if (this.busy) throw Error('Another setup operation is in progress.');
    this.busy = true;
    const payload = new Uint8Array(12 + body.length), d = view(payload);
    d.setUint16(0, 0xc0c0, true); d.setUint16(2, method, true); d.setUint32(4, 3000, true); d.setUint16(8, body.length, true); payload.set(body, 12);
    try {
      const result = await this.exchange(0x10, payload, 0x11), r = view(result);
      if (result.length < 12 || r.getUint16(0, true) !== 0xc0c0 || r.getUint16(2, true) !== method || r.getUint16(10, true) || result.length !== 12 + r.getUint16(8, true)) throw Error('Invalid setup response format.');
      if (r.getInt32(4, true) !== 0) {
        throw Error(method === 0x13 ? 'Could not save Telegram settings to the device.' : 'Could not save to the device. Check your input and Coco firmware version.');
      }
      return result.slice(12);
    } finally {payload.fill(0); this.busy = false;}
  }
  disconnect() {
    if (!this.closingPromise) this.closingPromise = this.closePort().finally(() => {this.closingPromise = null;});
    return this.closingPromise;
  }
  async closePort() {
    const release = this.connected;
    this.closing = true; this.fail(Error('USB connection closed.'));
    if (release && this.owner) {
      // Retire our binding, leaving the fresh HELLO unacknowledged for next host.
      try {const renewed = this.wait('hello'); await this.send(2, this.owner, 0, 32); await renewed;} catch {}
    }
    try {await this.reader?.cancel(); await this.reading;} catch {}
    this.reader?.releaseLock(); this.reader = null;
    try {await this.writer?.close();} catch {}
    this.writer?.releaseLock(); this.writer = null;
    try {await this.port?.close();} catch {}
    this.port = null; this.session = 0; this.parser.line = ''; this.owner?.fill(0); this.owner = null;
  }
}
