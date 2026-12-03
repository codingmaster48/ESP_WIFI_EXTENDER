/* Local-only dashboard. All displayed measurements come from /api/status. */
'use strict';
const $ = (id) => document.getElementById(id);
let snapshot = null;
let samples = [];
let timer = null;
let paused = false;
let busy = false;
let lastUptime = 0;
const POLL_MS = 5000;
const HISTORY_MS = 120000;

function text(id, value) { $(id).textContent = value; }
function signalName(rssi) {
  if (!Number.isFinite(rssi)) return 'No signal available';
  if (rssi >= -55) return 'Excellent signal';
  if (rssi >= -67) return 'Good signal';
  if (rssi >= -75) return 'Fair signal';
  return 'Weak signal';
}
function uptime(seconds) {
  const minutes = Math.floor(seconds / 60);
  if (minutes < 60) return `${minutes}m ${Math.floor(seconds % 60)}s`;
  const hours = Math.floor(minutes / 60);
  if (hours < 24) return `${hours}h ${minutes % 60}m`;
  return `${Math.floor(hours / 24)}d ${hours % 24}h`;
}
function notice(message) { text('notice', message); $('notice').hidden = !message; }
function renderChart(data) {
  const now = Date.now();
  if (data.uptime_seconds < lastUptime || !data.connected) samples = [];
  lastUptime = data.uptime_seconds;
  if (data.connected && Number.isFinite(data.rssi)) samples.push({ time: now, value: data.rssi });
  samples = samples.filter((sample) => now - sample.time <= HISTORY_MS);
  const points = samples.map((sample) => {
    const x = 600 * (1 - (now - sample.time) / HISTORY_MS);
    const y = 10 + (Math.max(-90, Math.min(-30, sample.value)) + 30) / -60 * 140;
    return `${x.toFixed(1)},${y.toFixed(1)}`;
  });
  $('signal-line').setAttribute('points', points.join(' '));
  text('chart-caption', !data.connected ? 'Router disconnected. Signal history resumes when it reconnects.' :
    samples.length < 2 ? 'Collecting signal samples… History starts when you open this page.' :
    `${samples.length} live samples · Signal strength, not download speed. Values outside −90 to −30 dBm are clipped in this chart.`);
}
function render(data) {
  snapshot = data;
  window.RelayAdmin.observe(data);
  document.body.classList.remove('stale');
  notice(window.RelayAdmin.pending() ? window.RelayAdmin.reconnectHint() : data.preview ? 'Design preview - Simulated device data. Live measurements appear after flashing the ESP32.' : '');
  text('live-state', paused ? 'Paused' : 'Live · 5s'); $('live-state').className = `live-pill${paused ? '' : ' live'}`;
  text('sharing-badge', data.sharing_configured === false ? 'Local network only' : data.sharing ? 'Internet sharing enabled' : data.connected ? 'Sharing not ready' : 'Router disconnected');
  $('sharing-badge').className = `status-badge${data.sharing ? '' : ' warning'}`;
  text('hero-title', data.sharing_configured === false ? 'Your local network is ready.' : data.sharing ? 'Your network, extended.' : data.connected ? 'Connected. Getting ready.' : 'Waiting for your router.');
  text('hero-description', data.sharing_configured === false ? 'Sharing is off. Enable it in Settings.' : data.sharing ? 'Your hotspot is ready.' :
    data.connected ? 'The router is connected. DNS and internet sharing are not ready yet.' : 'The repeater is trying to reconnect. Your local dashboard remains available.');
  text('hotspot-name', data.ap_ssid);
  text('visibility', data.hidden ? 'Hidden network' : 'Visible network');
  $('router-link').classList.toggle('active', data.connected);
  $('client-link').classList.toggle('active', data.ap_started && data.clients.length > 0);
  text('signal-value', data.rssi ?? '—');
  text('signal-label', signalName(data.rssi));
  $('signal-label').className = `metric-note ${Number.isFinite(data.rssi) && data.rssi >= -67 ? 'good' : 'weak'}`;
  text('client-count', data.clients_available ? data.clients.length : '—');
  text('client-limit', `/ ${data.max_clients}`);
  text('device-badge', data.clients_available ? data.clients.length : '—');
  text('internet-value', data.internet_verified ? 'Verified' : 'Unverified');
  $('internet-value').className = `metric-value word${data.internet_verified ? ' good' : ''}`;
  text('uptime', uptime(data.uptime_seconds));
  text('memory', `${Math.round(data.free_heap_bytes / 1024)} KB free memory`);
  for (const [id, key] of Object.entries({'router-name':'router_ssid','router-ip':'router_ip','gateway':'gateway','ap-ip':'ap_ip','dns':'dns'})) text(id, data[key] ?? 'Not assigned');
  text('channel', data.channel ? `${data.channel} · 20 MHz` : 'Not available');
  text('nat-state', data.sharing ? 'Enabled · NAPT' : 'Not ready');
  text('placement-tip', data.connected && data.rssi < -70 ? 'Weak signal. Move the ESP32 closer to your router.' : 'For better speeds, keep the ESP32 near your router.');
  text('updated', `Synced ${new Date().toLocaleTimeString([], {hour:'2-digit', minute:'2-digit', second:'2-digit'})}`);
  window.RelayDevices.update(data); renderChart(data);
}
function validate(data) {
  if (!data || typeof data.connected !== 'boolean' || typeof data.sharing !== 'boolean' ||
      typeof data.ap_ssid !== 'string' || typeof data.router_ssid !== 'string' ||
      !Number.isFinite(data.uptime_seconds) || !Number.isFinite(data.free_heap_bytes) ||
      !Array.isArray(data.clients) || !data.clients.every(c => typeof c.mac === 'string' && Number.isFinite(c.rssi))) {
    throw new Error('Invalid dashboard response');
  }
  return data;
}
async function refresh() {
  if (busy) return;
  clearTimeout(timer); busy = true; $('refresh').disabled = true;
  $('refresh').classList.add('is-refreshing');
  $('refresh').setAttribute('aria-busy', 'true');
  text('refresh-label', 'Refreshing');
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 4500);
  try {
    const response = await fetch('/api/status', { cache:'no-store', signal:controller.signal });
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    render(validate(await response.json()));
  } catch (error) {
    samples = []; // Do not draw a continuous signal trace across an unreachable period.
    document.body.classList.add('stale');
    text('live-state', 'Offline'); $('live-state').className = 'live-pill';
    text('sharing-badge', 'Device unreachable'); $('sharing-badge').className = 'status-badge warning';
    text('hero-title', 'Connection interrupted.');
    text('hero-description', 'Reconnect to the ESP32 hotspot to receive live updates.');
    $('router-link').classList.remove('active'); $('client-link').classList.remove('active');
    notice(window.RelayAdmin.pending() ? window.RelayAdmin.reconnectHint() : snapshot ? 'Live updates unavailable. The values below are from the last successful response and may be outdated.' :
      'Cannot reach the ESP32. Connect to its hotspot and open http://192.168.50.1. Retrying automatically.');
  } finally {
    clearTimeout(timeout); busy = false; $('refresh').disabled = false;
    $('refresh').classList.remove('is-refreshing');
    $('refresh').setAttribute('aria-busy', 'false');
    text('refresh-label', 'Refresh');
    if (!paused && !document.hidden) timer = setTimeout(refresh, POLL_MS);
  }
}
window.addEventListener('relay:refresh', refresh);
window.addEventListener('relay:restart', event => notice(event.detail));
$('refresh').addEventListener('click', refresh);
$('pause').addEventListener('click', () => {
  paused = !paused;
  $('pause').setAttribute('aria-pressed', String(paused));
  text('pause', paused ? 'Resume updates' : 'Pause updates');
  if (paused) {
    clearTimeout(timer); text('live-state', 'Paused'); $('live-state').className = 'live-pill';
  } else refresh();
});
document.addEventListener('visibilitychange', () => {
  clearTimeout(timer);
  if (!document.hidden && !paused) refresh();
});
refresh();
