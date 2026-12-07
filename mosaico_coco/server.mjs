import { createServer } from 'node:http';
import { timingSafeEqual } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

const sampleRate = 24_000;
const minBytes = sampleRate * 2 / 4;
const maxBytes = sampleRate * 2 * 8;
const maxReplyBytes = sampleRate * 2 * 60;
const pcmType = 'application/octet-stream';
const textType = 'text/plain; charset=utf-8';
const maxTextBytes = 8192;
const maxConversations = 64;
const maxTurns = 4;
const conversationIdleMs = 30 * 60_000;
const textPage = readFileSync(new URL('./text.html', import.meta.url));
const mochiExpressions = JSON.parse(readFileSync(new URL('./artifacts/mochi/manifest.json', import.meta.url), 'utf8'))
  .map(clip => clip.id);
const expressionTool = {
  type: 'function',
  name: 'set_mochi_expression',
  description: 'Choose one face for the answer Mochi is about to give. Match the actual tone of the final answer. For example use happy for good news, worried or sad for upsetting news, confirm for confirmation, complete for a neutral useful answer, and speaking for neutral voice playback.',
  parameters: {
    type: 'object',
    properties: { expression: { type: 'string', enum: mochiExpressions } },
    required: ['expression'],
    additionalProperties: false,
  },
};
const defaultTimeZone = process.env.COCO_TIME_ZONE ?? 'Asia/Seoul';
const defaultLocation = process.env.COCO_DEFAULT_LOCATION?.trim();
const defaultCity = process.env.COCO_DEFAULT_CITY?.trim();
const defaultCountry = process.env.COCO_DEFAULT_COUNTRY?.trim();
const koreanMetroNames = new Map([
  ['서울', 'Seoul'], ['부산', 'Busan'], ['대구', 'Daegu'], ['인천', 'Incheon'],
  ['광주', 'Gwangju'], ['대전', 'Daejeon'], ['울산', 'Ulsan'], ['세종', 'Sejong'],
]);
const koreanProvince = /(?:경기도|강원(?:도|특별자치도)|충청[남북]도|전라[남북]도|전북특별자치도|경상[남북]도|제주(?:도|특별자치도))/;
const weatherConditions = {
  0: 'clear', 1: 'mostly clear', 2: 'partly cloudy', 3: 'overcast', 45: 'fog', 48: 'freezing fog',
  51: 'light drizzle', 53: 'moderate drizzle', 55: 'heavy drizzle', 56: 'light freezing drizzle', 57: 'heavy freezing drizzle',
  61: 'light rain', 63: 'moderate rain', 65: 'heavy rain', 66: 'light freezing rain', 67: 'heavy freezing rain',
  71: 'light snow', 73: 'moderate snow', 75: 'heavy snow', 77: 'snow grains',
  80: 'light rain showers', 81: 'moderate rain showers', 82: 'heavy rain showers', 85: 'light snow showers', 86: 'heavy snow showers',
  95: 'thunderstorm', 96: 'thunderstorm with small hail', 97: 'heavy thunderstorm', 99: 'thunderstorm with heavy hail',
};
const clockTool = {
  type: 'function',
  name: 'get_current_time',
  description: 'Read the current date, weekday and time from the gateway clock. Use for questions such as "지금 몇 시야?" or "오늘 며칠이야?".',
  parameters: {
    type: 'object',
    properties: {
      time_zone: { type: 'string', description: 'IANA time zone when specified, e.g. America/New_York. Omit to use the gateway default.' },
    },
    additionalProperties: false,
  },
};

function readCurrentTime({ time_zone = defaultTimeZone } = {}) {
  try {
    const now = new Date();
    const clock = new Intl.DateTimeFormat('en-GB', {
      timeZone: time_zone, dateStyle: 'full', timeStyle: 'medium', hourCycle: 'h23',
    });
    return { local_time: clock.format(now), time_zone: clock.resolvedOptions().timeZone, utc_time: now.toISOString() };
  } catch (error) {
    if (!(error instanceof RangeError)) throw error;
    return { error: 'The time zone is invalid. Ask the user for the city or time zone.' };
  }
}
const searchGuidance = {
  weather: 'Prefer the local meteorological authority and cite the specific local forecast or observation page. Use the requested location and local date. Label each value as a forecast or observation with its valid time. If a timestamp or location cannot be verified, say so and do not characterize the forecast as current conditions.',
  markets: 'Identify the ticker, exchange, and currency. Prefer the exchange or a reputable market source. State the quote timestamp and distinguish delayed quotes, last close, and active trading. When sources disagree, prefer a clearly dated value and mark any ambiguity. Never guess missing prices or timestamps.',
  general: 'Use authoritative and recent sources. State the publication or update date when relevant.',
};
const cocoInstructions = [
  'You are Mosaico Coco. Answer directly in the user’s language in one short sentence for a small device screen and spoken playback. Use a second sentence only if needed.',
  'Use plain text. Omit citations, URLs, source names, headings, unsolicited advice, and follow-up offers. State each fact only once and avoid parenthetical restatements.',
  'Use get_current_time for the current time, date or weekday. For weather, market prices, current news, and other time-sensitive facts, call lookup_current_information before answering. For a latest South Korean stock quote, include stock_code (삼성전자 or 삼전 is 005930, 삼성전자우 is 005935) and stock_exchange (KRX by default, NXT only when requested). State the exchange, price, quote date and local time even in a short reply. Copy the quote price exactly. Say whether it is an intraday, delayed, or closing quote as appropriate. Take the time from the quote, never from the time the search was performed.',
  'Resolve places in follow-ups such as “그럼 내일은?” from the conversation. For weather, resolve relative days using local_today, local_tomorrow, and local_day_after_tomorrow from the fresh tool result. Use the forecast row matching that date and never infer today’s date from the conversation.',
  'For weather without a place in the request or conversation, or requests about the user’s area, set location_scope to default and omit city, region and country_code. For a named place, set location_scope to explicit, preserve it in the lookup question, and include its city, province or state, and country code when known. For example, 경기도 화성시 maps to city 화성시, region 경기도, country_code KR. For non-local questions set location_scope to none.',
  'Use results only for the requested date and place. For a daily weather forecast, combine the condition and high and low temperatures in one neutral sentence, e.g. “오늘 수원은 약한 비가 예상되고, 최고 18도, 최저 11도예요.” Base intensity on the condition, not on the precipitation probability. Use the location’s local day and omit the timezone label unless asked. Report timestamps when necessary and distinguish model estimates from observations. If lookup fails, say the information could not be verified.',
].join(' ');
const lookupTool = {
  type: 'function',
  name: 'lookup_current_information',
  description: 'Look up live or time-sensitive information, including weather, stock quotes, exchange rates, news, and public schedules.',
  parameters: {
    type: 'object',
    properties: {
      category: { type: 'string', enum: Object.keys(searchGuidance) },
      question: { type: 'string', description: 'Self-contained lookup question with the relevant place, time, or ticker.' },
      city: { type: 'string', description: 'For current weather or forecasts, the city name only in the local language, e.g. 화성시.' },
      region: { type: 'string', description: 'For weather, the province or state when named or previously established. Example: 경기도.' },
      country_code: { type: 'string', description: 'Two-letter country code when known, e.g. KR for South Korea.' },
      stock_code: { type: 'string', description: 'Set only for the latest price of an identified South Korean stock. Use its six-digit code, e.g. 005930 for 삼성전자 or 삼전. Omit for historical prices, indices, and market analysis.' },
      stock_exchange: { type: 'string', enum: ['KRX', 'NXT'], description: 'Use KRX unless the user asks for NXT or 넥스트레이드.' },
      location_scope: { type: 'string', enum: ['default', 'explicit', 'none'], description: 'Use default for weather without a place or requests about the user’s area, explicit when the user names a place, and none for non-local questions.' },
    },
    required: ['category', 'question', 'location_scope'],
    additionalProperties: false,
  },
};

async function lookupWeather(city, region, countryCode, signal) {
  const qualified = city.match(new RegExp(`^(${koreanProvince.source})\\s+(.+)$`));
  if (qualified) {
    region = qualified[1];
    city = qualified[2];
  }
  countryCode = typeof countryCode === 'string' ? countryCode.trim().toUpperCase() : '';
  if (!countryCode && (koreanProvince.test(region ?? '') || /^(?:화성시?|hwaseong)$/i.test(city))) countryCode = 'KR';
  if (countryCode === 'KR' && /^(?:hwaseong|화성)$/i.test(city) &&
      (!region || /^(?:경기도|gyeonggi(?:-do)?)$/i.test(region))) {
    city = '화성시';
    region ||= '경기도';
  }
  const metroName = value => koreanMetroNames.get(value.replace(/(?:특별자치시|특별시|광역시)$/, '')) ??
    [...koreanMetroNames.values()].find(name => name.toLowerCase() === value.toLowerCase());
  const metro = (!countryCode || countryCode === 'KR') && metroName(city);
  if (metro && region && metroName(region) === metro) region = metro;
  const searchName = metro || city;
  const geocode = new URL('https://geocoding-api.open-meteo.com/v1/search');
  geocode.search = new URLSearchParams({ name: region ? `${searchName}, ${region}` : searchName,
    count: '10', language: countryCode === 'KR' && !metro ? 'ko' : 'en' });
  if (metro) geocode.searchParams.set('countryCode', 'KR');
  else if (/^[A-Z]{2}$/.test(countryCode)) geocode.searchParams.set('countryCode', countryCode);
  const locations = await fetch(geocode, { signal });
  if (!locations.ok) throw new Error(`Open-Meteo geocoding HTTP ${locations.status}`);
  const { results = [] } = await locations.json();
  const metroPlace = metro && results.find(entry => entry.name === metro && entry.admin1 === metro);
  const exact = results.filter(entry => entry.name.toLocaleLowerCase() === searchName.toLocaleLowerCase());
  const [place, ...alternatives] = metroPlace ? [metroPlace] : exact.length ? exact : results;
  if (!place) return null;
  if (alternatives.length) {
    return { error: 'Multiple matching locations. Ask the user which province or country they mean.',
      locations: results.map(({ name, admin1, country }) => ({ name, admin1, country })) };
  }

  const forecast = new URL('https://api.open-meteo.com/v1/forecast');
  forecast.search = new URLSearchParams({
    latitude: place.latitude, longitude: place.longitude, timezone: 'auto',
    current: 'temperature_2m,apparent_temperature,precipitation,weather_code,wind_speed_10m',
    daily: 'weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max',
    forecast_days: '7',
  });
  const response = await fetch(forecast, { signal });
  if (!response.ok) throw new Error(`Open-Meteo forecast HTTP ${response.status}`);
  const data = await response.json();
  if (!data.current?.time || !data.daily?.time?.length) throw new Error('Open-Meteo returned no usable forecast');
  console.log('Open-Meteo forecast lookup completed');
  return {
    provider: 'Open-Meteo',
    location: [place.name, place.admin1, place.country].filter(Boolean).join(', '),
    caveat: 'Current conditions are model estimates. Daily condition is the most severe condition expected that day, and peak precipitation probability is a daily maximum. Neither describes how long precipitation lasts. Times use the location’s timezone.',
    timezone: data.timezone,
    local_today: data.daily.time[0],
    local_tomorrow: data.daily.time[1],
    local_day_after_tomorrow: data.daily.time[2],
    current: { ...data.current, condition: weatherConditions[data.current.weather_code] },
    current_units: data.current_units,
    daily: data.daily.time.map((date, index) => ({
      date,
      condition: weatherConditions[data.daily.weather_code[index]],
      high_c: data.daily.temperature_2m_max[index],
      low_c: data.daily.temperature_2m_min[index],
      peak_precipitation_probability_percent: data.daily.precipitation_probability_max[index],
    })),
  };
}

async function lookupDomesticQuote(code, exchange, signal) {
  const response = await fetch(`https://m.stock.naver.com/api/stock/${code}/basic`, {
    signal: AbortSignal.any([signal, AbortSignal.timeout(7000)]),
    cache: 'no-store',
  });
  if (!response.ok) throw new Error(`Domestic quote HTTP ${response.status}`);
  const stock = await response.json();
  const nxt = exchange === 'NXT' ? stock.overMarketPriceInfo : undefined;
  const price = nxt ? nxt.overPrice : stock.closePrice;
  const tradedAt = nxt ? nxt.localTradedAt : stock.localTradedAt;
  const market = nxt ? nxt.overMarketStatus : stock.marketStatus;
  if ((exchange === 'NXT' && !nxt) || typeof stock.stockName !== 'string' ||
      !/^[\d,]+$/.test(price) || !/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d+)?\+09:00$/.test(tradedAt) ||
      !Number.isFinite(Date.parse(tradedAt)) || !['OPEN', 'CLOSE'].includes(market)) {
    throw new Error('Domestic quote missing a price, trading session, or timestamp');
  }
  const quote = {
    stock: stock.stockName, exchange, stock_code: code, price_krw: price,
    traded_at_kst: tradedAt, market_status: market,
    session: nxt ? nxt.tradingSessionType : stock.marketSessionType,
    ...(exchange === 'KRX' && typeof stock.delayTimeName === 'string' && { delay_label: stock.delayTimeName }),
  };
  console.log(`Domestic quote ${code} ${exchange} ${price} KRW ${tradedAt} ${market}`);
  return quote;
}

async function lookupCurrentInformation({ category, question, city, region, country_code, location_scope, stock_code, stock_exchange }, apiKey, signal) {
  if (!Object.hasOwn(searchGuidance, category) || typeof question !== 'string' || !question.trim() || question.length > 2000) {
    throw new Error('Invalid current-information lookup');
  }
  if (category === 'markets' && typeof stock_code === 'string' && /^\d{6}$/.test(stock_code)) {
    try {
      return await lookupDomesticQuote(stock_code, stock_exchange === 'NXT' ? 'NXT' : 'KRX', signal);
    } catch (error) {
      if (signal.aborted) throw error;
      console.error(error.message);
      return { error: 'The latest domestic stock price and its timestamp could not be verified.' };
    }
  }
  const useDefault = category !== 'markets' && location_scope === 'default' && !city && defaultLocation;
  if (useDefault && category === 'weather') {
    city = defaultCity;
    region = defaultLocation.match(koreanProvince)?.[0];
    country_code = defaultCountry;
  }
  if (category === 'weather' && typeof city === 'string' && city.trim() && city.length <= 100) {
    try {
      const qualifier = typeof region === 'string' && region.trim().length <= 100 ? region.trim() : undefined;
      const weather = await lookupWeather(city.trim(), qualifier, country_code, signal);
      if (weather) return weather;
    } catch (error) {
      if (signal.aborted) throw error;
      console.error(error.message);
    }
  }
  const response = await fetch('https://api.openai.com/v1/responses', {
    method: 'POST',
    headers: { Authorization: `Bearer ${apiKey}`, 'Content-Type': 'application/json' },
    body: JSON.stringify({
      model: process.env.COCO_SEARCH_MODEL ?? 'gpt-5.4-mini',
      instructions: `Search the live web to answer the lookup. ${searchGuidance[category]} Report what the sources actually support, in the language of the question. Keep citations in annotations and omit source lists and URLs from the answer text.`,
      input: useDefault ? `Location: ${defaultLocation}\nQuestion: ${question}` : question,
      tools: [{ type: 'web_search' }],
      tool_choice: 'required',
      include: ['web_search_call.action.sources'],
      store: true,
      metadata: { app: 'mosaico_coco', category },
    }),
    signal,
  });
  if (!response.ok) throw new Error(`OpenAI web search HTTP ${response.status} (${response.headers.get('x-request-id') ?? 'no request ID'})`);
  const result = await response.json();
  const parts = result.output.flatMap(item => item.type === 'message' ? item.content : [])
    .filter(part => part.type === 'output_text');
  const text = parts.map(part => part.text).join('\n');
  const searches = result.output.filter(item => item.type === 'web_search_call' && item.status === 'completed');
  const citations = parts.flatMap(part => part.annotations ?? [])
    .filter(annotation => annotation.type === 'url_citation');
  const sourceItems = citations.length ? citations : searches.flatMap(item => item.action?.sources ?? []);
  const sources = [...new Set(sourceItems.map(source => source.url)
    .filter(url => typeof url === 'string' && /^https?:\/\//.test(url)))].slice(0, 4);
  const searched = searches.length > 0;
  console.log(`OpenAI Responses ${result.id} category=${category} status=${result.status} web_search=${searched}`);
  if (result.status !== 'completed' || !searched || !text || !sources.length) {
    throw new Error('OpenAI web search returned no answer with a verifiable source');
  }
  return { text };
}

export function askOpenAI(input, apiKey, model, signal, conversation, onExpression) {
  return askRealtime(input, 'audio', apiKey, model, signal, conversation, onExpression);
}

export function askOpenAIText(prompt, apiKey, model, signal, conversation, onExpression) {
  return askRealtime(prompt, 'text', apiKey, model, signal, conversation, onExpression);
}

function askRealtime(input, modality, apiKey, model, signal, conversation, onExpression) {
  return new Promise((resolve, reject) => {
    const url = new URL('wss://api.openai.com/v1/realtime');
    url.searchParams.set('model', model);
    const socket = new WebSocket(url, { headers: { Authorization: `Bearer ${apiKey}` } });
    const chunks = [];
    let lookups = 0;
    let toolCalls = 0;
    let size = 0;
    let finished = false;
    const hasAudioInput = modality === 'audio' && Buffer.isBuffer(input);
    let inputTranscript = hasAudioInput ? undefined : input;
    let answerTranscript;
    let expression;
    let pendingTranscript;
    const send = event => socket.send(JSON.stringify(event));
    const abort = () => finish(new Error('Coco request timed out or disconnected'));
    function finish(error) {
      if (finished) return;
      finished = true;
      clearTimeout(pendingTranscript);
      signal.removeEventListener('abort', abort);
      socket.close();
      if (error) {
        reject(error);
        return;
      }
      if (conversation && inputTranscript && answerTranscript) {
        conversation.turns.push({
          user: inputTranscript.slice(0, 2000), assistant: answerTranscript.slice(0, 2000),
        });
        if (conversation.turns.length > maxTurns) conversation.turns.shift();
      }
      if (expression) onExpression?.(expression);
      if (modality === 'audio') {
        resolve(Buffer.concat(chunks, size));
      }
      else resolve(answerTranscript);
    }

    socket.addEventListener('open', () => {
      const format = { type: 'audio/pcm', rate: sampleRate };
      send({
        type: 'session.update',
        session: {
          type: 'realtime',
          instructions: cocoInstructions + (onExpression ? ' After any information lookups and before every final answer, call set_mochi_expression once. Then give the answer. Keep the expression ID out of the answer.' : ''),
          output_modalities: [modality],
          tracing: { workflow_name: 'Mosaico Coco', metadata: { modality } },
          tools: onExpression ? [clockTool, lookupTool, expressionTool] : [clockTool, lookupTool],
          tool_choice: 'auto',
          ...(modality === 'audio' && {
            audio: {
              input: {
                format, turn_detection: null,
                ...(conversation && hasAudioInput && { transcription: { model: 'gpt-transcribe' } }),
              },
              output: { format, voice: 'marin' },
            },
          }),
        },
      });
    });
    socket.addEventListener('message', async ({ data }) => {
      if (finished) return;
      try {
        const event = JSON.parse(data);
        switch (event.type) {
          case 'session.updated':
            for (const turn of conversation?.turns ?? []) {
              send({ type: 'conversation.item.create', item: {
                type: 'message', role: 'user', content: [{ type: 'input_text', text: turn.user }],
              } });
              send({ type: 'conversation.item.create', item: {
                type: 'message', role: 'assistant', content: [{ type: 'output_text', text: turn.assistant }],
              } });
            }
            if (hasAudioInput) {
              send({ type: 'input_audio_buffer.append', audio: input.toString('base64') });
              send({ type: 'input_audio_buffer.commit' });
            } else {
              send({ type: 'conversation.item.create', item: {
                type: 'message', role: 'user', content: [{ type: 'input_text', text: input }],
              } });
              send({ type: 'response.create' });
            }
            break;
          case 'input_audio_buffer.committed':
            send({ type: 'response.create' });
            break;
          case 'conversation.item.input_audio_transcription.completed':
          case 'conversation.item.input_audio_transcription.failed':
            inputTranscript = (event.transcript ?? '').trim();
            if (pendingTranscript) finish();
            break;
          case 'response.output_audio.delta': {
            const chunk = Buffer.from(event.delta, 'base64');
            size += chunk.length;
            if (size > maxReplyBytes) throw new Error('OpenAI audio reply exceeded 60 seconds');
            chunks.push(chunk);
            break;
          }
          case 'response.output_text.delta':
            size += Buffer.byteLength(event.delta);
            if (size > maxTextBytes) throw new Error('OpenAI text reply exceeded the limit');
            chunks.push(event.delta);
            break;
          case 'response.done': {
            if (event.response.status !== 'completed') {
              throw new Error(`OpenAI reply failed (${event.response.status})`);
            }
            const calls = event.response.output.filter(item => item.type === 'function_call');
            if (calls.length) {
              chunks.length = 0;
              size = 0;
              for (const call of calls) {
                toolCalls++;
                let result = { error: 'Current information could not be verified.' };
                if (toolCalls <= 6 && call.name === clockTool.name) {
                  result = readCurrentTime(JSON.parse(call.arguments));
                } else if (onExpression && call.name === expressionTool.name) {
                  const choice = JSON.parse(call.arguments).expression;
                  if (mochiExpressions.includes(choice)) {
                    expression = choice;
                    result = { expression };
                  } else result = { error: 'Choose a supported Mochi expression.' };
                } else if (toolCalls <= 6 && call.name === lookupTool.name && lookups++ < 3) {
                  try {
                    result = await lookupCurrentInformation(JSON.parse(call.arguments), apiKey, signal);
                  } catch (error) {
                    console.error(error.message);
                  }
                }
                if (finished) return;
                send({ type: 'conversation.item.create', item: {
                  type: 'function_call_output', call_id: call.call_id, output: JSON.stringify(result),
                } });
              }
              send({ type: 'response.create', response: { tool_choice: toolCalls >= 6 ? 'none' : 'auto' } });
              break;
            }
            if (size === 0 || (modality === 'audio' && size % 2)) throw new Error('OpenAI returned an empty or invalid reply');
            answerTranscript = modality === 'text' ? chunks.join('').trim() :
              event.response.output.flatMap(item => item.content ?? []).map(part => part.transcript ?? '').join(' ').trim();
            if (conversation && answerTranscript && inputTranscript === undefined) {
              pendingTranscript = setTimeout(finish, 1000);
            } else finish();
            break;
          }
          case 'error':
            throw new Error(`OpenAI Realtime error: ${event.error.code ?? event.error.type}`);
        }
      } catch (error) {
        finish(error);
      }
    });
    socket.addEventListener('error', () => finish(new Error('OpenAI WebSocket connection failed')));
    socket.addEventListener('close', () => finish(new Error('OpenAI WebSocket closed early')));
    signal.addEventListener('abort', abort, { once: true });
    if (signal.aborted) abort();
  });
}

export function createGateway(token, answer, answerText, handleLocalRequest) {
  const expected = Buffer.from(`Bearer ${token}`);
  const conversations = new Map();
  const server = createServer({ requestTimeout: 15_000 }, async (req, res) => {
    if (handleLocalRequest && await handleLocalRequest(req, res)) return;
    if (req.method === 'GET' && req.url === '/health') {
      res.writeHead(200).end('ok\n');
      return;
    }
    if (req.method === 'GET' && req.url === '/' && answerText) {
      res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8' }).end(textPage);
      return;
    }
    const isText = req.url === '/text' && Boolean(answerText);
    if (req.method !== 'POST' || (req.url !== '/voice' && !isText)) {
      res.writeHead(404).end();
      return;
    }
    const auth = Buffer.from(req.headers.authorization ?? '');
    const host = req.headers.host ?? '';
    const localTextPage = isText &&
      ['127.0.0.1', '::1', '::ffff:127.0.0.1'].includes(req.socket.remoteAddress) &&
      /^(?:localhost|127\.0\.0\.1|\[::1\])(?::\d+)?$/i.test(host) &&
      req.headers.origin === `http://${host}`;
    if (!localTextPage && (auth.length !== expected.length || !timingSafeEqual(auth, expected))) {
      res.writeHead(401, { Connection: 'close' }).end();
      return;
    }
    const size = Number(req.headers['content-length']);
    const contentType = isText ? textType : pcmType;
    if (req.headers['content-type'] !== contentType) {
      res.writeHead(415, { Connection: 'close' }).end();
      return;
    }
    const limit = isText ? maxTextBytes : maxBytes;
    if (!Number.isInteger(size) || size < (isText ? 1 : minBytes) ||
        size > limit || (!isText && size % 2)) {
      res.writeHead(size > limit ? 413 : 400, { Connection: 'close' }).end();
      return;
    }

    const disconnected = new AbortController();
    res.once('close', () => disconnected.abort());
    const signal = AbortSignal.any([disconnected.signal, AbortSignal.timeout(60_000)]);
    let conversation;
    try {
      const chunks = [];
      for await (const chunk of req) chunks.push(chunk);
      const body = Buffer.concat(chunks);
      const input = isText ? body.toString('utf8').trim() : body;
      if (body.length !== size || !input.length) {
        res.writeHead(400).end();
        return;
      }
      const conversationId = req.headers['x-coco-conversation'];
      if (conversationId) {
        if (!/^[0-9a-f]{32}$/.test(conversationId)) {
          res.writeHead(400).end();
          return;
        }
        const now = Date.now();
        for (const [id, entry] of conversations) {
          if (!entry.active && now - entry.lastUsed >= conversationIdleMs) conversations.delete(id);
        }
        const previous = conversations.get(conversationId);
        if (previous?.active || (!previous && conversations.size >= maxConversations)) {
          res.writeHead(previous ? 409 : 503).end();
          return;
        }
        conversation = previous ?? { turns: [] };
        conversation.active = true;
        conversations.set(conversationId, conversation);
      }
      let expression = isText ? 'complete' : 'speaking';
      const reply = await (isText ? answerText : answer)(input, signal, conversation, choice => {
        if (mochiExpressions.includes(choice)) {
          expression = choice;
          console.log(`OpenAI chose Mochi expression: ${choice}`);
        }
      });
      if (!isText && reply === null) {
        res.writeHead(422).end();
        return;
      }
      if (!isText && reply.hostPlayback) {
        res.writeHead(200, { 'Content-Type': 'text/plain', 'Content-Length': 1,
          'X-Coco-Expression': expression, 'X-Coco-Playback': 'host' });
        res.flushHeaders();
        const played = await reply.hostPlayback;
        if (!res.destroyed) res.end(played ? '1' : '0');
        return;
      }
      res.writeHead(200, { 'Content-Type': contentType, 'Content-Length': Buffer.byteLength(reply),
        'X-Coco-Expression': expression }).end(reply);
    } catch (error) {
      if (!res.destroyed) {
        console.error(error.message);
        res.writeHead(502).end();
      }
    } finally {
      if (conversation) {
        conversation.active = false;
        conversation.lastUsed = Date.now();
      }
    }
  });
  return server;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const {
    OPENAI_API_KEY = process.env.OPEN_API_KEY,
    COCO_DEVICE_TOKEN = process.env.MOCO_DEVICE_TOKEN,
    COCO_HOST = process.env.MOCO_HOST ?? '127.0.0.1',
    COCO_PORT = process.env.MOCO_PORT ?? '8787',
    COCO_MODEL = process.env.MOCO_MODEL ?? 'gpt-realtime-2.1-mini',
  } = process.env;
  if (!OPENAI_API_KEY || !COCO_DEVICE_TOKEN) {
    throw new Error('Set OPENAI_API_KEY and COCO_DEVICE_TOKEN before starting Coco.');
  }
  createGateway(
    COCO_DEVICE_TOKEN,
    (pcm, signal, conversation, onExpression) => askOpenAI(pcm, OPENAI_API_KEY, COCO_MODEL, signal, conversation, onExpression),
    (prompt, signal, conversation, onExpression) => askOpenAIText(prompt, OPENAI_API_KEY, COCO_MODEL, signal, conversation, onExpression),
  )
    .listen(Number(COCO_PORT), COCO_HOST, () => console.log(`Coco listening on ${COCO_HOST}:${COCO_PORT}`));
}
