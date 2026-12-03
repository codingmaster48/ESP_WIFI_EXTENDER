'use strict';
(() => {
  const $ = id => document.getElementById(id);
  let snapshot = null, rules = [], loading = false, lastLoad = 0, actionBusy = false;
  const admin = () => window.RelayAdmin;
  function feedback(message) { $('devices-feedback').textContent = message; }
  const ruleFor = mac => rules.find(rule => rule.mac.toLowerCase() === mac.toLowerCase());
  function element(tag, className, text) {
    const node = document.createElement(tag); node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  }
  function button(label, callback, danger = false) {
    const node = element('button', `button compact ${danger ? 'danger' : 'secondary'}`, label);
    node.type = 'button'; node.disabled = !admin().unlocked() || actionBusy || admin().pending();
    node.addEventListener('click', callback); return node;
  }
  async function loadRules() {
    if (loading || !admin().unlocked()) return;
    loading = true;
    try {
      const result = await admin().request('/api/clients');
      if (!Array.isArray(result.rules)) throw new Error('Invalid saved device response');
      rules = result.rules; lastLoad = Date.now(); render();
    } catch (error) { feedback(error.message); }
    finally { loading = false; }
  }
  async function action(body) {
    if (actionBusy || admin().pending()) throw new Error('Wait for the current action to finish.');
    actionBusy = true; render();
    try {
      const result = await admin().request('/api/client', {method:'POST', body});
      feedback(result.message); await loadRules();
      window.dispatchEvent(new CustomEvent('relay:refresh'));
      return result;
    } finally { actionBusy = false; render(); }
  }
  function edit(mac) {
    const saved = ruleFor(mac);
    $('edit-device-mac').value = mac;
    $('edit-device-name').value = saved?.name || '';
    $('edit-device-blocked').checked = saved?.blocked || false;
    $('device-edit-feedback').textContent = '';
    $('device-dialog').showModal(); $('edit-device-name').focus();
  }
  async function disconnect(mac) {
    if (!await admin().confirm('Disconnect this device?', `${mac} will be disconnected once. It can reconnect automatically. If this is your current device, the dashboard will lose its connection.`, 'Disconnect')) return;
    try { await action({action:'disconnect', mac}); } catch (error) { feedback(error.message); }
  }
  async function forget(mac) {
    if (!await admin().confirm('Forget this saved device?', `Remove the friendly name and block rule for ${mac}. A blocked device will be allowed to reconnect.`, 'Forget device')) return;
    try { await action({action:'forget', mac}); } catch (error) { feedback(error.message); }
  }
  function render() {
    const clients = snapshot?.clients || [];
    const query = $('device-search').value.trim().toLowerCase();
    const list = $('device-list'); list.replaceChildren();
    const filtered = clients.filter(client => `${client.mac} ${ruleFor(client.mac)?.name || ''}`.toLowerCase().includes(query));
    if (!snapshot || !snapshot.clients_available || !filtered.length) {
      list.append(element('p', 'empty-state', !snapshot ? 'Waiting for device information...' :
        !snapshot.clients_available ? 'Client information unavailable.' :
        query ? 'No devices match that name or MAC.' : 'No devices connected yet.'));
    }
    filtered.forEach(client => {
      const saved = ruleFor(client.mac);
      const row = element('div', 'device-row');
      const identity = element('div', 'device-identity');
      const avatar = element('span', 'device-avatar', '▣'); avatar.setAttribute('aria-hidden', 'true');
      const info = element('div', '');
      info.append(element('p', 'device-name', saved?.name || `Device ${client.mac.slice(-5).toUpperCase()}`), element('p', 'device-mac', client.mac));
      identity.append(avatar, info);
      const signal = element('div', 'device-signal', `${client.rssi} dBm`);
      signal.append(element('small', '', saved?.blocked ? 'Blocking pending' : 'Associated'));
      const actions = element('div', 'device-actions');
      actions.append(button('Edit', () => edit(client.mac)), button('Disconnect', () => disconnect(client.mac), true));
      row.append(identity, signal, actions); list.append(row);
    });
    const savedList = $('saved-devices'); savedList.replaceChildren();
    const canEdit = admin().unlocked() && !admin().pending();
    $('devices-lock-hint').hidden = admin().unlocked();
    $('add-device-fields').disabled = !canEdit || actionBusy;
    $('rule-count').textContent = `${rules.length} / 32`;
    if (!admin().unlocked() || !rules.length) savedList.append(element('p', 'empty-state', admin().unlocked() ? 'No saved rules. Edit a connected device or add its MAC below.' : 'Unlock editing in Settings to view saved rules.'));
    if (admin().unlocked()) rules.forEach(rule => {
      const row = element('div', 'saved-device-row');
      const info = element('div', '');
      info.append(element('p', 'device-name', rule.name || `Device ${rule.mac.slice(-5).toUpperCase()}`), element('p', 'device-mac', rule.mac));
      const state = element('span', `rule-badge ${rule.blocked ? 'blocked' : ''}`, rule.blocked ? 'Blocked' : 'Allowed');
      const actions = element('div', 'device-actions');
      actions.append(button('Edit', () => edit(rule.mac)), button('Forget', () => forget(rule.mac), true));
      row.append(info, state, actions); savedList.append(row);
    });
  }
  async function saveRule(mac, name, blocked) {
    if (new TextEncoder().encode(name).length > 32 || /[\x00-\x1f\x7f]/.test(name)) throw new Error('Names must be at most 32 bytes with no control characters.');
    if (blocked && !ruleFor(mac)?.blocked && !await admin().confirm('Block this device?', `Reject ${mac} now and after restarts. If this is your current device you will lose access; use another device to unblock it. Private MAC changes can bypass this rule.`, 'Block device')) return false;
    await action({action:'save', mac, name, blocked}); return true;
  }
  $('device-edit-cancel').addEventListener('click', () => $('device-dialog').close());
  $('device-edit-form').addEventListener('submit', async event => {
    event.preventDefault(); $('device-edit-save').disabled = true;
    try {
      if (await saveRule($('edit-device-mac').value, $('edit-device-name').value.trim(), $('edit-device-blocked').checked)) $('device-dialog').close();
    } catch (error) { $('device-edit-feedback').textContent = error.message; }
    finally { $('device-edit-save').disabled = false; }
  });
  $('add-device-form').addEventListener('submit', async event => {
    event.preventDefault();
    try {
      if (await saveRule($('new-device-mac').value.toLowerCase(), $('new-device-name').value.trim(), $('new-device-blocked').checked)) $('add-device-form').reset();
    } catch (error) { feedback(error.message); }
  });
  $('device-search').addEventListener('input', render);
  window.addEventListener('relay:auth', event => {
    if (event.detail) loadRules();
    else { rules = []; $('device-dialog').close(); }
    render();
  });
  window.addEventListener('relay:restart', render);
  window.addEventListener('relay:reconnected', () => { render(); loadRules(); });
  window.RelayDevices = { update(data) {
    snapshot = data; render();
    if (admin().unlocked() && Date.now() - lastLoad > 15000) loadRules();
  }};
  render();
})();
