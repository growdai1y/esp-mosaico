// SPDX-License-Identifier: Apache-2.0
import { createConnection } from 'node:net';

const host = 'api.open-meteo.com';
const address = Buffer.from([198, 51, 100, 17]);
const bridgeAddress = Buffer.from([198, 51, 100, 18]);
const bridgeHost = 'mosaico-weather.test';
export const bridgePath = '/__weather_current';

export async function serveWeather(request, response) {
    if (request.method !== 'GET' || request.headers.host !== bridgeHost) {
        response.writeHead(403).end();
        return;
    }
    const query = new URL(request.url, 'http://' + bridgeHost).searchParams;
    const latitude = query.get('latitude');
    const longitude = query.get('longitude');
    const coordinate = /^\d{2,3}\.\d{4}$/;
    if (!coordinate.test(latitude ?? '') || !coordinate.test(longitude ?? '') ||
        Number(latitude) < 32.7 || Number(latitude) > 39.1 ||
        Number(longitude) < 124.3 || Number(longitude) > 132.1) {
        response.writeHead(400).end();
        return;
    }
    const upstream = new URL('https://' + host + '/v1/forecast');
    upstream.search = new URLSearchParams({
        latitude, longitude,
        current: 'weather_code,temperature_2m,wind_speed_10m,wind_direction_10m',
        wind_speed_unit: 'ms',
    });
    try {
        const result = await fetch(upstream, { signal: AbortSignal.timeout(6000), redirect: 'error' });
        if (!result.ok) throw new Error('weather provider unavailable');
        const { current } = await result.json();
        const keys = ['weather_code', 'temperature_2m', 'wind_speed_10m', 'wind_direction_10m'];
        if (!current || !keys.every(key => Number.isFinite(current[key]))) {
            throw new Error('weather fields unavailable');
        }
        const body = JSON.stringify({ current: Object.fromEntries(keys.map(key => [key, current[key]])) });
        response.writeHead(200, {
            'Content-Type': 'application/json', 'Content-Length': Buffer.byteLength(body), Connection: 'close',
        }).end(body);
    } catch (error) {
        console.warn('Preview weather provider request failed:', error.cause?.code ?? error.name);
        response.writeHead(502, { Connection: 'close' }).end();
    }
}
const bodyLimit = 220_000;

export function createWeatherNetwork() {
    const sessions = new Map();
    const purge = setInterval(() => {
        for (const [key, session] of sessions) {
            if (Date.now() - session.seen > 30_000) {
                for (const socket of session.flows.values()) socket.destroy();
                sessions.delete(key);
            }
        }
    }, 5000);
    purge.unref();

    return async (request, response) => {
        if (request.method !== 'POST' || request.headers.origin !== 'http://' + request.headers.host) {
            response.writeHead(403).end();
            return;
        }
        try {
            let raw = '';
            for await (const block of request) {
                raw += block;
                if (raw.length > bodyLimit) throw new Error('request too large');
            }
            const { key, jobs } = JSON.parse(raw);
            if (!/^[0-9a-f-]{36}$/.test(key) || !Array.isArray(jobs) || jobs.length > 96) {
                response.writeHead(400).end();
                return;
            }
            let session = sessions.get(key);
            if (!session) {
                if (sessions.size >= 16) {
                    response.writeHead(503).end();
                    return;
                }
                session = { flows: new Map(), events: [], seen: 0, received: 0 };
                sessions.set(key, session);
            }
            session.seen = Date.now();
            function send(kind, id, arg = 0, data = Buffer.alloc(0)) {
                session.received += data.length;
                if (session.events.length < 192 && session.received < 128_000) {
                    session.events.push([kind, id, arg, data.toString('base64')]);
                } else if (session.flows.has(id)) {
                    session.flows.get(id).destroy();
                }
            }
            for (const [kind, id, port, encoded] of jobs) {
                if (!Number.isInteger(id) || typeof encoded !== 'string') continue;
                const data = Buffer.from(encoded, 'base64');
                if (kind === 8) {
                    const name = data.toString().toLowerCase().replace(/\.$/, '');
                    const resolved = name === bridgeHost ? bridgeAddress :
                        name === host ? address : name === 'pool.ntp.org' ? Buffer.from([10, 0, 2, 3]) : null;
                    if (port === 1 && resolved) send(8, id, 60, resolved);
                    else if (port === 28 && resolved) send(8, id, 60);
                    else send(9, id, 3);
                    continue;
                }

                let socket = session.flows.get(id);
                if (kind === 1) {
                    const bridge = port === 80 && data.equals(bridgeAddress);
                    const direct = port === 443 && data.equals(address);
                    if (socket || session.flows.size >= 2 || (!bridge && !direct)) {
                        send(2, id, 3);
                        continue;
                    }
                    socket = createConnection(bridge
                        ? { host: '127.0.0.1', port: request.socket.localPort }
                        : { host, port: 443, family: 4 });
                    session.flows.set(id, socket);
                    let connected = false;
                    socket.setTimeout(10_000, () => socket.destroy(new Error('weather timeout')));
                    socket.on('connect', () => { connected = true; send(1, id, 32_768); });
                    socket.on('data', data => send(3, id, 0, data));
                    socket.on('end', () => send(4, id));
                    socket.on('error', () => send(connected ? 5 : 2, id, 2));
                    socket.on('close', () => session.flows.delete(id));
                } else if (socket) {
                    if (kind === 2) {
                        socket.write(data, error => { if (!error) send(6, id, data.length); });
                    } else if (kind === 3) {
                        socket.end();
                    } else if (kind === 4) {
                        socket.destroy();
                    }
                }
            }
            const events = session.events.splice(0);
            session.received = 0;
            response.writeHead(200, { 'Content-Type': 'application/json' }).end(JSON.stringify(events));
        } catch {
            if (!response.headersSent) response.writeHead(400).end();
        }
    };
}
