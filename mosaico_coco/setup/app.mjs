import {IrisSerial} from './iris-serial.mjs';
import {SetupController, supported} from './app-state.mjs';
const $ = id => document.getElementById(id);
const messages = {disconnected: 'Run Coco, then click Connect Mosaico via USB.', connecting: 'Waiting for Coco…', ready: 'Connected. Paste your API key.', saving: 'Saving to the device. Keep USB connected.', saved: 'Saved. Disconnect, restart Coco, then reconnect to check key status.'};
function message(value, error = false) {$('status').textContent = value; $('status').dataset.error = String(error);}
function clearKey() {$('key').value = ''; $('key').type = 'password'; $('reveal').textContent = 'Show'; $('reveal').setAttribute('aria-pressed', 'false');}
function clearTelegram() {$('telegram-form').reset();}
const client = new IrisSerial({onDisconnect(error) {controller.lost(); clearKey(); clearTelegram(); message(error.message, true);}});
const controller = new SetupController(client, render);
function render() {
  const busy = ['connecting', 'saving', 'disconnecting'].includes(controller.state);
  const connected = client.connected;
  $('connect').disabled = busy || connected;
  $('disconnect').disabled = busy || !connected;
  for (const id of ['key', 'save', 'reveal']) $(id).disabled = busy || !connected;
  const telegram = controller.telegramPresent;
  $('telegram-fields').disabled = busy || !connected || telegram === null;
  $('telegram-status').textContent = telegram === null ? connected && !busy ? 'Update Coco' : 'Not checked'
    : telegram ? 'Settings saved' : 'Not saved';
  $('badge').textContent = connected ? 'Connected' : 'Disconnected';
  $('registered').textContent = controller.present === null ? 'Key status unknown' : controller.present ? 'Saved' : 'Not saved';
  $('device').hidden = !connected;
  if (connected && controller.device) $('device').textContent = 'Device ID · ' + controller.device.deviceId;
  if (messages[controller.state]) message(messages[controller.state]);
}
$('connect').addEventListener('click', async () => {
  try {
    const port = await navigator.serial.requestPort({filters: [{usbVendorId: 0x303a}]});
    await controller.connect(port);
    if (controller.present) message('This device has a saved key. You can disconnect USB and use Coco. Save a new key to replace it.');
  } catch (error) {
    if (error.name === 'NotFoundError') message('Port selection canceled. Click Connect to try again.');
    else message(error.message, true);
  }
});
$('disconnect').addEventListener('click', async () => {await controller.disconnect(); clearKey(); clearTelegram(); message('USB disconnected. You can restart Coco or unplug the cable.');});
$('form').addEventListener('submit', async event => {
  event.preventDefault();
  try {await controller.save($('key').value);}
  catch (error) {message(error.message, true);}
  finally {clearKey();}
});
$('reveal').addEventListener('click', () => {const shown = $('key').type === 'password'; $('key').type = shown ? 'text' : 'password'; $('reveal').textContent = shown ? 'Hide' : 'Show'; $('reveal').setAttribute('aria-pressed', String(shown));});
$('telegram-form').addEventListener('submit', async event => {
  event.preventDefault();
  try {
    await controller.saveTelegram({
      botToken: $('telegram-bot-token').value, chatId: $('telegram-chat-id').value,
      telegramName: $('telegram-name').value, mosaicoName: $('mosaico-name').value,
    });
    clearTelegram();
    message('Telegram settings saved. Disconnect and restart Coco.');
  } catch (error) {message(error.message, true);}
  finally {$('telegram-bot-token').value = '';}
});
window.addEventListener('pagehide', () => {clearKey(); clearTelegram(); void controller.disconnect();});
render();
if (!supported(navigator, window.isSecureContext)) {
  $('connect').disabled = true;
  message('USB setup is unavailable in this browser. Open this page on localhost or HTTPS using desktop Chrome or Edge with Web Serial support.', true);
}
