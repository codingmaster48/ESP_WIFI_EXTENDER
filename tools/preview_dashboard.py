"""Local-only UI preview with simulated data and in-memory admin actions.
Preview-only key is printed at startup (simulated state only).
Run: python tools/preview_dashboard.py --port 8765 --scenario connected
"""
import argparse
import json
import re
import time
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Lock

ASSETS = Path(__file__).resolve().parents[1] / 'main/web/assets'
DEMO_KEY = 'PREVIEW_ONLY_DEMO_KEY'
DEFAULTS = dict(router_ssid='Router SSID', ap_ssid='ESP32 Hotspot', hidden=True,
                sharing=True, power_save=False, max_clients=4, channel=1, bandwidth=20)
CLIENTS = [dict(mac='aa:f8:ad:88:91:78', rssi=-43), dict(mac='bc:11:22:33:44:55', rssi=-68)]

class Preview(SimpleHTTPRequestHandler):
    def json_response(self, code, value):
        body = json.dumps(value).encode()
        self.send_response(code)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def authorized(self):
        if self.headers.get('X-Relay-Key') != DEMO_KEY:
            self.json_response(401, dict(message='Preview: use the demo admin password printed in the terminal.'))
            return False
        return True

    def do_GET(self):
        path = self.path.split('?')[0]
        if path == '/api/status':
            if self.server.scenario == 'offline':
                self.json_response(503, dict(message='Preview: device offline'))
                return
            connected = self.server.scenario != 'disconnected'
            with self.server.state_lock:
                s = self.server.settings.copy()
                clients = [c for c in CLIENTS if c['mac'] not in self.server.disconnected and
                           not self.server.rules.get(c['mac'], {}).get('blocked')]
            data = dict(preview=True, connected=connected, ap_started=True,
                        sharing=connected and s['sharing'], sharing_configured=s['sharing'],
                        internet_verified=connected, hidden=s['hidden'], router_ssid=s['router_ssid'],
                        ap_ssid=s['ap_ssid'], router_ip='192.168.68.118' if connected else '0.0.0.0',
                        gateway='192.168.68.1', ap_ip='192.168.50.1', dns='192.168.68.1' if connected else None,
                        rssi=-64 if connected else None, channel=3 if connected else s['channel'],
                        max_clients=s['max_clients'], bandwidth_mhz=s['bandwidth'], power_save=s['power_save'],
                        uptime_seconds=int(time.monotonic()-self.server.boot), free_heap_bytes=172032,
                        sdk='Preview', clients_available=True,
                        clients=clients[:s['max_clients']] if self.server.scenario == 'connected' else [])
            self.json_response(200, data)
        elif path in ('/api/settings', '/api/clients'):
            if not self.authorized(): return
            with self.server.state_lock:
                data = dict(self.server.settings, restart_pending=False) if path == '/api/settings' else dict(rules=list(self.server.rules.values()), limit=32)
            self.json_response(200, data)
        else:
            super().do_GET()

    def do_POST(self):
        if not self.authorized(): return
        try:
            length = int(self.headers.get('Content-Length', '0'))
            if not 2 <= length <= 1536: raise ValueError('Body must be 2-1536 bytes')
            data = json.loads(self.rfile.read(length))
            if not isinstance(data, dict): raise ValueError('Expected an object')
            with self.server.state_lock:
                if self.path == '/api/settings':
                    required = set(DEFAULTS) | {'router_password', 'ap_password'}
                    if set(data) != required: raise ValueError('Missing or unexpected fields')
                    if not (isinstance(data['max_clients'], int) and 1 <= data['max_clients'] <= 10): raise ValueError('Client limit must be 1-10')
                    if data['bandwidth'] not in (20, 40) or data['channel'] not in range(1, 12): raise ValueError('Invalid radio setting')
                    for key in ('router_ssid', 'ap_ssid'):
                        if not isinstance(data[key], str) or not 1 <= len(data[key].encode()) <= 32: raise ValueError('Invalid SSID')
                    for key in ('router_password', 'ap_password'):
                        if not isinstance(data[key], str) or data[key] and not 8 <= len(data[key].encode()) <= 63: raise ValueError('Invalid password')
                    self.server.settings = {key: data[key] for key in DEFAULTS}
                    self.server.boot = time.monotonic()
                elif self.path == '/api/client':
                    mac = data.get('mac', '').lower()
                    if not re.fullmatch(r'(?:[0-9a-f]{2}:){5}[0-9a-f]{2}', mac): raise ValueError('Invalid MAC')
                    if data.get('action') == 'save':
                        if len(data.get('name', '').encode()) > 32: raise ValueError('Name too long')
                        if mac not in self.server.rules and len(self.server.rules) >= 32: raise ValueError('Rule limit reached')
                        self.server.rules[mac] = dict(mac=mac, name=data['name'], blocked=bool(data['blocked']))
                    elif data.get('action') == 'forget': self.server.rules.pop(mac, None)
                    elif data.get('action') == 'disconnect': self.server.disconnected.add(mac)
                    else: raise ValueError('Unknown device action')
                elif self.path == '/api/system':
                    if data.get('action') == 'restore_network_defaults': self.server.settings = DEFAULTS.copy()
                    elif data.get('action') != 'restart': raise ValueError('Unknown system action')
                    self.server.boot = time.monotonic()
                    self.server.disconnected.clear()
                else:
                    self.json_response(404, dict(message='Unknown route'))
                    return
            self.json_response(200 if self.path == '/api/client' else 202,
                               dict(message='Preview action applied to simulated state only.'))
        except (ValueError, KeyError, TypeError) as error:
            self.json_response(400, dict(message=str(error)))

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, default=8765)
    parser.add_argument('--scenario', choices=['connected', 'disconnected', 'empty', 'offline'], default='connected')
    args = parser.parse_args()
    server = ThreadingHTTPServer(('127.0.0.1', args.port), partial(Preview, directory=str(ASSETS)))
    server.scenario = args.scenario
    server.settings = DEFAULTS.copy()
    server.rules = {}
    server.disconnected = set()
    server.state_lock = Lock()
    server.boot = time.monotonic() - 8024
    print(f'Local preview: http://127.0.0.1:{args.port} (simulated {args.scenario} data)', flush=True)
    print(f'Preview-only admin password: {DEMO_KEY}', flush=True)
    server.serve_forever()
