'use strict';
(() => {
  const $ = id => document.getElementById(id);
  const admin = () => window.RelayAdmin;
  const ids = {router_ssid:'router-ssid', router_password:'router-password', ap_ssid:'ap-ssid', ap_password:'ap-password',
    hidden:'hidden-network', sharing:'sharing-enabled', power_save:'power-save', max_clients:'max-clients', channel:'wifi-channel', bandwidth:'bandwidth'};
  const booleans = ['hidden','sharing','power_save'];
  const numbers = ['max_clients','channel','bandwidth'];
  let original = null, busy = false, dirty = false;
  function feedback(value) { $('settings-feedback').textContent = value; }
  function updateAccess() {
    const enabled = admin().unlocked() && original && !busy && !admin().pending();
    $('settings-fields').disabled = !enabled;
    $('restart-device').disabled = !admin().unlocked() || busy || admin().pending();
    $('restore-defaults').disabled = $('restart-device').disabled;
  }
  function populate(data) {
    original = data;
    for (const [key, id] of Object.entries(ids)) {
      if (booleans.includes(key)) $(id).checked = !!data[key];
      else $(id).value = key.endsWith('password') ? '' : data[key];
    }
    dirty = false; $('settings-dirty').textContent = 'No unsaved changes'; updateAccess();
  }
  async function load() {
    if (!admin().unlocked()) return;
    busy = true; updateAccess();
    try {
      const data = await admin().request('/api/settings');
      if (typeof data.router_ssid !== 'string' || typeof data.ap_ssid !== 'string') throw new Error('Invalid settings response');
      populate(data); feedback(data.restart_pending ? 'Restart already pending. Reconnect shortly.' : '');
      if (data.restart_pending) admin().restarting('A restart is already pending. Reconnect shortly using the saved hotspot details.');
    } catch (error) { feedback(error.message); }
    finally { busy = false; updateAccess(); }
  }
  function collect() {
    const value = {};
    for (const [key, id] of Object.entries(ids)) {
      value[key] = booleans.includes(key) ? $(id).checked : numbers.includes(key) ? Number($(id).value) : $(id).value;
    }
    for (const key of ['router_ssid','ap_ssid']) {
      const length = new TextEncoder().encode(value[key]).length;
      if (!length || length > 32 || /[\x00-\x1f\x7f]/.test(value[key])) throw new Error('Network names must be 1-32 bytes without control characters.');
    }
    for (const key of ['router_password','ap_password']) {
      const length = new TextEncoder().encode(value[key]).length;
      if (length && (length < 8 || length > 63 || /[\x00-\x1f\x7f]/.test(value[key]))) throw new Error('New passwords must be 8-63 bytes without control characters.');
    }
    return value;
  }
  $('settings-form').addEventListener('input', () => { dirty = true; $('settings-dirty').textContent = 'You have unsaved changes'; });
  $('discard-settings').addEventListener('click', () => { if (original) populate(original); feedback('Changes discarded.'); });
  $('settings-form').addEventListener('submit', async event => {
    event.preventDefault();
    if (busy || !admin().unlocked() || admin().pending()) return;
    try {
      const candidate = collect();
      const message = `Save these settings and restart? Reconnect to "${candidate.ap_ssid}" using ${candidate.ap_password ? 'the new password you entered' : 'your current hotspot password'}. ${candidate.hidden ? 'This network will be hidden; add it manually.' : 'The network name will appear in scans.'} All connected devices will briefly disconnect.`;
      if (!await admin().confirm('Apply connectivity settings?', message, 'Save & restart')) return;
      busy = true; updateAccess();
      await admin().request('/api/settings', {method:'POST', body:candidate});
      dirty = false;
      $('router-password').value = ''; $('ap-password').value = '';
      const hint = `Settings saved. Reconnect to "${candidate.ap_ssid}" ${candidate.hidden ? '(hidden network)' : ''} using your chosen password, then reopen http://192.168.50.1.`;
      feedback(hint); admin().restarting(hint);
    } catch (error) { feedback(error.message); }
    finally { busy = false; updateAccess(); }
  });
  async function systemAction(action) {
    const reset = action === 'restore_network_defaults';
    const message = reset ? 'Restore the Wi-Fi settings compiled into this firmware and restart? The hotspot name/password may change. Saved device names, block rules stay intact; the admin password is unchanged.' : 'Restart the ESP32 now? All clients will disconnect briefly. Saved settings and device rules remain unchanged.';
    if (!await admin().confirm(reset ? 'Restore network defaults?' : 'Restart device?', message, reset ? 'Restore & restart' : 'Restart')) return;
    busy = true; updateAccess();
    try {
      await admin().request('/api/system', {method:'POST', body:{action}});
      dirty = false;
      const hint = reset ? 'Restarting with compiled network defaults. Reconnect using the original hotspot credentials.' : 'Restarting the ESP32. Wait a few seconds and reconnect to the hotspot.';
      $('system-feedback').textContent = hint; admin().restarting(hint);
    } catch (error) { $('system-feedback').textContent = error.message; }
    finally { busy = false; updateAccess(); }
  }
  $('restart-device').addEventListener('click', () => systemAction('restart'));
  $('restore-defaults').addEventListener('click', () => systemAction('restore_network_defaults'));
  window.addEventListener('relay:auth', event => {
    if (event.detail) load();
    else {
      original = null; dirty = false; $('router-password').value = ''; $('ap-password').value = ''; updateAccess();
    }
  });
  window.addEventListener('relay:restart', updateAccess);
  window.addEventListener('relay:reconnected', () => { $('system-feedback').textContent = 'Device reconnected.'; load(); });
  window.addEventListener('beforeunload', event => { if (dirty && !admin().pending()) { event.preventDefault(); event.returnValue = ''; } });
})();
