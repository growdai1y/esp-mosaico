// SPDX-License-Identifier: Apache-2.0
const key = 'mosaico-water.region.v1';
const savePattern = /water_weather: Weather region saved (\d+) (\d+)(?:\x1b\[[\d;]*m)*\r?$/;

export function isRegion(lat, lon) {
    return Number.isInteger(lat) && lat >= 327000 && lat <= 391000 &&
        Number.isInteger(lon) && lon >= 1243000 && lon <= 1321000;
}

export function createRegionStorage() {
    const fragments = new Map();
    return {
        handle(text) {
            let message;
            try { message = JSON.parse(text); } catch { return; }
            if (message?.t !== 'serial' || typeof message.data !== 'string') return;
            const lines = ((fragments.get(message.src) ?? '') + message.data).split('\n');
            fragments.set(message.src, lines.pop().slice(-256));
            for (const line of lines) {
                const match = line.match(savePattern);
                if (!match) continue;
                const lat = Number(match[1]), lon = Number(match[2]);
                if (isRegion(lat, lon)) {
                    try { localStorage.setItem(key, JSON.stringify([lat, lon])); }
                    catch { /* Storage may be disabled in this browser. */ }
                }
            }
        },

        async image() {
            let lastRegion;
            try { lastRegion = JSON.parse(localStorage.getItem(key)); }
            catch { return null; }
            if (!Array.isArray(lastRegion) || !isRegion(lastRegion[0], lastRegion[1])) return null;
            const [lat, lon] = lastRegion;
            try {
                const response = await fetch('/__mosaico_region?' + new URLSearchParams({ lat, lon }));
                if (response.ok) return await response.arrayBuffer();
            } catch {
                // A missing seed uses the firmware default on this boot.
            }
            return null;
        },
    };
}
