// SPDX-License-Identifier: Apache-2.0
const toBase64 = bytes => {
    let value = '';
    for (let i = 0; i < bytes.length; i += 8192) {
        value += String.fromCharCode(...bytes.subarray(i, i + 8192));
    }
    return btoa(value);
};
const fromBase64 = value => Uint8Array.from(atob(value), c => c.charCodeAt(0));

export function createWeatherRelay() {
    let state;
    return {
        reset() { state = undefined; },
        enable(wasm, emu) {
            if (wasm.esp32sim_nat_relay?.(emu, 7) === 0) {
                state = { key: crypto.randomUUID(), pending: [], jobs: [], flows: new Set(), next: 0, busy: false };
            }
        },
        drain(wasm, emu, withBytes) {
            const relay = state;
            if (!relay) return;
            while (relay.pending.length) {
                const event = relay.pending[0];
                const [kind, id, arg, bytes] = event;
                const applied = bytes.length
                    ? withBytes(bytes, (ptr, size) => wasm.esp32sim_nat_event(emu, kind, id, arg, ptr, size))
                    : wasm.esp32sim_nat_event(emu, kind, id, arg, 0, 0);
                if (kind === 3 && applied > 0 && applied < bytes.length) {
                    event[3] = bytes.subarray(applied);
                    break;
                }
                if (kind === 2 || kind === 5) relay.flows.delete(id);
                relay.pending.shift();
            }
            const count = wasm.esp32sim_nat_take(emu);
            if (count) {
                const data = new Uint8Array(wasm.memory.buffer, wasm.esp32sim_nat_ptr(emu), count);
                const bytes = new DataView(data.buffer, data.byteOffset, data.byteLength);
                for (let at = 0; at + 12 <= count;) {
                    const kind = bytes.getUint8(at);
                    const port = bytes.getUint16(at + 2, true);
                    const id = bytes.getUint32(at + 4, true);
                    const size = bytes.getUint32(at + 8, true);
                    if (size > count - at - 12) break;
                    if (kind === 1) relay.flows.add(id);
                    if (kind === 4) relay.flows.delete(id);
                    if (kind < 5 || kind === 8) {
                        relay.jobs.push([kind, id, port, toBase64(data.subarray(at + 12, at + 12 + size))]);
                    }
                    at += 12 + ((size + 3) & ~3);
                }
            }
            if (relay.busy || relay.pending.length > 64 ||
                (!relay.jobs.length && (!relay.flows.size || performance.now() < relay.next))) return;
            const jobs = relay.jobs.splice(0, 64);
            relay.busy = true;
            relay.next = performance.now() + 60;
            fetch('/__weather_net', {
                method: 'POST', headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ key: relay.key, jobs }), signal: AbortSignal.timeout(4000),
            }).then(response => {
                if (!response.ok) throw new Error('relay unavailable');
                return response.json();
            }).then(events => {
                for (const [kind, id, arg, value] of events) {
                    relay.pending.push([kind, id, arg, fromBase64(value)]);
                }
            }).catch(() => {
                for (const [kind, id] of jobs) {
                    if (kind === 8) relay.pending.push([9, id, 2, new Uint8Array()]);
                }
                for (const id of relay.flows) relay.pending.push([5, id, 0, new Uint8Array()]);
                relay.flows.clear();
            }).finally(() => { relay.busy = false; });
        },
    };
}
