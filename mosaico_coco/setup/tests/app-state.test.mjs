import {test} from 'node:test';
import assert from 'node:assert/strict';
import {SetupController, normalizeKey, supported} from '../app-state.mjs';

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
  const client = {connected: false, calls: [], present: false,
    async connect() {this.connected = true; return {deviceId: 'abc', bootId: '123'};},
    async disconnect() {this.connected = false;},
    async rpc(method, bytes) {this.calls.push(method); if (method === 0x11) {this.present = true; this.saved = bytes.slice();return new Uint8Array();} return Uint8Array.of(this.present ? 1 : 0);},
  };
  const controller = new SetupController(client); return {client, controller};
}
test('save acknowledges and checks registered status before success', async () => {
  const {client, controller} = fixture(); await controller.connect({});
  assert.equal(controller.state, 'ready'); assert.equal(controller.present, false);
  await controller.save('test-key'); assert.equal(controller.state, 'saved');
  assert.deepEqual(client.calls, [0x10, 0x11, 0x10]); assert.equal(controller.present, true);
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
  await assert.rejects(controller.save('bad key')); assert.deepEqual(client.calls, [0x10]);
  let release; client.rpc = () => new Promise(resolve => {release = resolve;});
  const save = controller.save('key'); await assert.rejects(controller.save('second'));
  controller.lost(); release(new Uint8Array()); await assert.rejects(save);
});
