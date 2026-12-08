import {test} from 'node:test';
import assert from 'node:assert/strict';
import {SetupController, encodeTelegram, normalizeKey, supported} from '../app-state.mjs';

test('capability check requires serial and secure context', () => {
  assert.equal(supported({serial: {}}, true), true);
  assert.equal(supported({}, true), false); assert.equal(supported({serial: {}}, false), false);
});
test('keys trim only edges and reject malformed or oversized values', () => {
  assert.equal(normalizeKey(' \r\nabc-123\n'), 'abc-123');
  assert.equal(normalizeKey('a'.repeat(1024)).length, 1024);
  for (const value of ['', ' ', 'a b', 'a\0b', '한글', 'a'.repeat(1025)]) assert.throws(() => normalizeKey(value));
});
function fixture() {
  const client = {connected: false, calls: [], present: false, telegramPresent: false,
    async connect() {this.connected = true; return {deviceId: 'abc', bootId: '123'};},
    async disconnect() {this.connected = false;},
    async rpc(method, bytes) {
      this.calls.push(method);
      if (method === 0x11) {this.present = true; this.saved = bytes.slice(); return new Uint8Array();}
      if (method === 0x13) {this.telegramPresent = true; this.telegram = bytes.slice(); this.original = bytes; return new Uint8Array();}
      return Uint8Array.of((method === 0x12 ? this.telegramPresent : this.present) ? 1 : 0);
    },
  };
  const controller = new SetupController(client); return {client, controller};
}
test('save acknowledges and checks registered status before success', async () => {
  const {client, controller} = fixture(); await controller.connect({});
  assert.equal(controller.state, 'ready'); assert.equal(controller.present, false);
  await controller.save('test-key'); assert.equal(controller.state, 'saved');
  assert.deepEqual(client.calls, [0x10, 0x12, 0x11, 0x10]); assert.equal(controller.present, true);
});
test('save failure and unplug never report success; no automatic replay', async () => {
  const {client, controller} = fixture(); await controller.connect({});
  client.rpc = async () => {throw Error('unplug');};
  await assert.rejects(controller.save('test-key')); assert.equal(controller.state, 'error');
  controller.lost(); assert.equal(controller.state, 'disconnected');
  await assert.rejects(controller.save('test-key'));
});
test('rejected connection releases port; retry can connect', async () => {
  const {client, controller} = fixture(); const good = client.connect;
  client.connect = async () => {throw Error('wrong port');};
  await assert.rejects(controller.connect({})); assert.equal(controller.state, 'error');
  assert.equal(client.connected, false); client.connect = good;
  await controller.connect({}); assert.equal(controller.state, 'ready');
});
test('disconnect remains busy until transport release completes', async () => {
  const {client, controller} = fixture(); await controller.connect({});
  let release; client.disconnect = () => new Promise(resolve => {release = resolve;});
  const closing = controller.disconnect(); assert.equal(controller.state, 'disconnecting');
  await assert.rejects(controller.connect({})); release(); await closing;
  assert.equal(controller.state, 'disconnected');
});
test('invalid replacement never reaches device and reentrant save is blocked', async () => {
  const {client, controller} = fixture(); await controller.connect({});
  await assert.rejects(controller.save('bad key')); assert.deepEqual(client.calls, [0x10, 0x12]);
  let release; client.rpc = () => new Promise(resolve => {release = resolve;});
  const save = controller.save('key'); await assert.rejects(controller.save('second'));
  controller.lost(); release(new Uint8Array()); await assert.rejects(save);
});

const telegram = {botToken: '12345:fixture-token', chatId: '-1001234567890', telegramName: '아빠', mosaicoName: '승재'};
test('Telegram fields use length-prefixed UTF-8 and reject invalid input before USB', () => {
  const bytes = encodeTelegram(telegram), fields = [], decoder = new TextDecoder();
  for (let offset = 0; offset < bytes.length;) {
    const length = bytes[offset++];
    fields.push(decoder.decode(bytes.subarray(offset, offset + length)));
    offset += length;
  }
  assert.deepEqual(fields, Object.values(telegram));
  for (const invalid of [{chatId: '0'}, {chatId: '4503599627370496'}, {botToken: 'bad:key'},
    {telegramName: '아'.repeat(22)}, {mosaicoName: 'line\nline'}]) {
    assert.throws(() => encodeTelegram({...telegram, ...invalid}));
  }
});

test('Telegram save is verified independently and clears the transport buffer', async () => {
  const {client, controller} = fixture();
  await controller.connect({});
  await controller.saveTelegram(telegram);
  assert.deepEqual(client.calls, [0x10, 0x12, 0x13, 0x12]);
  assert.deepEqual(client.telegram, encodeTelegram(telegram));
  assert.ok(client.original.every(byte => byte === 0));
  assert.equal(controller.telegramPresent, true);
  assert.equal(controller.present, false);
});

test('older firmware still allows OpenAI key setup', async () => {
  const {client, controller} = fixture(), rpc = client.rpc;
  client.rpc = function (method, bytes) {
    if (method === 0x12) throw Object.assign(Error('Unknown method'), {code: 0x105});
    return rpc.call(this, method, bytes);
  };
  await controller.connect({});
  assert.equal(controller.telegramPresent, null);
  await assert.rejects(controller.saveTelegram(telegram), /Update Coco/);
  await controller.save('test-key');
  assert.equal(controller.present, true);
});
