export const supported = (navigator, secure) => Boolean(secure && navigator.serial);
export function normalizeKey(value) {
  const key = value.trim();
  if (!/^[\x21-\x7e]{1,1024}$/.test(key)) throw Error('Enter a key with 1–1024 ASCII characters. Spaces and line breaks inside the key are not allowed.');
  return key;
}

export function encodeTelegram({botToken, chatId, telegramName, mosaicoName}) {
  const token = botToken.trim(), id = chatId.trim();
  if (token.length > 127 || !/^\d{1,16}:[A-Za-z0-9_-]+$/.test(token) ||
      !BigInt(token.split(':')[0])) throw Error('Enter a valid Telegram bot token.');
  if (!/^-?[1-9]\d{0,15}$/.test(id) || BigInt(id.replace(/^-/, '')) > 4503599627370495n) {
    throw Error('Enter a numeric Telegram chat ID, including the minus sign for a group.');
  }
  const encoder = new TextEncoder();
  const names = [telegramName, mosaicoName].map(value => {
    const name = value.trim();
    const bytes = encoder.encode(name);
    if (!bytes.length || bytes.length > 64 || /[\u0000-\u001f\u007f-\u009f\u2028\u2029]/u.test(name)) {
      throw Error('Each display name must be a single line of 1–64 UTF-8 bytes.');
    }
    return bytes;
  });
  const fields = [encoder.encode(token), encoder.encode(id), ...names];
  const payload = new Uint8Array(fields.reduce((total, field) => total + 1 + field.length, 0));
  let offset = 0;
  for (const field of fields) {
    payload[offset++] = field.length;
    payload.set(field, offset);
    offset += field.length;
    field.fill(0);
  }
  return payload;
}

export class SetupController {
  constructor(client, changed = () => {}) {
    this.client = client; this.changed = changed; this.state = 'disconnected'; this.present = null; this.telegramPresent = null; this.generation = 0;
  }
  update(state) {this.state = state; this.changed(this);}
  lost() {this.generation++; this.present = null; this.telegramPresent = null; this.update('disconnected');}
  async status(telegram = false) {
    const response = await this.client.rpc(telegram ? 0x12 : 0x10, new Uint8Array());
    if (response.length !== 1 || response[0] > 1) {
      throw Error(telegram ? 'Cannot check Telegram settings status.' : 'Could not read key status. Check your Coco firmware version.');
    }
    this[telegram ? 'telegramPresent' : 'present'] = response[0] === 1;
  }
  async connect(port) {
    if (['connecting', 'saving', 'disconnecting'].includes(this.state)) throw Error('Another operation is in progress.');
    const generation = ++this.generation; this.update('connecting');
    try {
      await this.client.disconnect(); this.device = await this.client.connect(port);
      await this.status();
      try {await this.status(true);}
      catch (error) {
        if (error.code !== 0x105) throw error;
        this.telegramPresent = null;
      }
      if (generation !== this.generation) throw Error('The USB connection changed.');
      this.update('ready');
    } catch (error) {await this.client.disconnect(); this.present = this.telegramPresent = null; this.update('error'); throw error;}
  }
  async save(value) {
    await this.saveSettings(() => new TextEncoder().encode(normalizeKey(value)), false);
  }
  async saveTelegram(value) {
    await this.saveSettings(() => encodeTelegram(value), true);
  }
  async saveSettings(encode, telegram) {
    if (!this.client.connected || !['ready', 'saved', 'error'].includes(this.state)) throw Error('Connect Coco via USB first.');
    if (telegram && this.telegramPresent === null) throw Error('Update Coco to use Telegram setup.');
    const bytes = encode();
    const generation = this.generation; this.update('saving');
    try {
      const response = await this.client.rpc(telegram ? 0x13 : 0x11, bytes);
      if (response.length || generation !== this.generation || !this.client.connected) {
        throw Error(telegram ? 'Telegram save was not confirmed. Reconnect to check its status.' : 'Could not verify the save result. Reconnect and check key status.');
      }
      await this.status(telegram);
      if (!(telegram ? this.telegramPresent : this.present) || generation !== this.generation) {
        throw Error(telegram ? 'Could not confirm the saved Telegram settings.' : 'Could not verify key status.');
      }
      this.update('saved');
    } catch (error) {if (generation === this.generation) this.update('error'); throw error;}
    finally {bytes.fill(0);}
  }
  async disconnect() {
    this.generation++; this.present = this.telegramPresent = null; this.update('disconnecting');
    try {await this.client.disconnect();} finally {this.update('disconnected');}
  }
}
