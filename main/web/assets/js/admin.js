'use strict';
(() => {
  let key = '';
  let restart = null;
  let lastUptime = 0;
  const $ = id => document.getElementById(id);
  function authChanged() {
    $('admin-form').hidden = !!key;
    $('admin-unlocked').hidden = !key;
    $('admin-status').textContent = key ? 'Unlocked' : 'Locked';
    window.dispatchEvent(new CustomEvent('relay:auth', {detail:!!key}));
  }
  async function request(path, options = {}) {
    if (!key) throw new Error('Unlock editing in Settings first.');
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 7000);
    try {
      const response = await fetch(path, {
        method:options.method || 'GET', cache:'no-store', signal:controller.signal,
        headers:{'X-Relay-Key':key, ...(options.body ? {'Content-Type':'application/json'} : {})},
        body:options.body ? JSON.stringify(options.body) : undefined
      });
      const result = await response.json();
      if (response.status === 401) { key = ''; authChanged(); }
      if (!response.ok) throw new Error(result.message || `Request failed (${response.status})`);
      return result;
    } catch (error) {
      if (error.name === 'AbortError') throw new Error('Request timed out. Reconnect and check the saved state before retrying.');
      throw error;
    } finally { clearTimeout(timeout); }
  }
  let resolveConfirm;
  function finishConfirm(accepted) {
    if (!resolveConfirm) return;
    const resolve = resolveConfirm; resolveConfirm = null;
    $('confirm-dialog').close(); resolve(accepted);
  }
  function confirmAction(title, message, label = 'Continue') {
    if (resolveConfirm) return Promise.resolve(false);
    $('confirm-title').textContent = title; $('confirm-message').textContent = message;
    $('confirm-accept').textContent = label;
    $('confirm-dialog').showModal();
    $('confirm-cancel').focus();
    return new Promise(resolve => { resolveConfirm = resolve; });
  }
  $('confirm-cancel').addEventListener('click', () => finishConfirm(false));
  $('confirm-accept').addEventListener('click', () => finishConfirm(true));
  $('confirm-dialog').addEventListener('cancel', event => { event.preventDefault(); finishConfirm(false); });
  $('confirm-dialog').addEventListener('close', () => finishConfirm(false));
  $('admin-form').addEventListener('submit', async event => {
    event.preventDefault();
    const button = $('admin-form').querySelector('button'); button.disabled = true;
    key = $('admin-key').value;
    $('admin-key').value = '';
    try {
      if (!/^[\x21-\x7e]{8,63}$/.test(key)) throw new Error('Enter your admin password (8-63 characters, no spaces).');
      await request('/api/settings');
      $('admin-feedback').textContent = 'Editing unlocked for this tab.'; authChanged();
    } catch (error) { key = ''; $('admin-feedback').textContent = error.message; authChanged(); }
    finally { button.disabled = false; }
  });
  $('admin-lock').addEventListener('click', () => { key = ''; authChanged(); $('admin-feedback').textContent = 'Editing locked.'; });
  window.RelayAdmin = {
    request, confirm:confirmAction, unlocked:() => !!key,
    pending:() => !!restart,
    reconnectHint:() => restart?.hint || '',
    restarting(hint) {
      restart = {uptime:lastUptime, hint};
      window.dispatchEvent(new CustomEvent('relay:restart', {detail:hint}));
    },
    observe(data) {
      lastUptime = data.uptime_seconds;
      if (restart && data.uptime_seconds < restart.uptime) {
        restart = null;
        window.dispatchEvent(new CustomEvent('relay:reconnected'));
      }
    }
  };
})();
