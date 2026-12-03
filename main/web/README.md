# Local dashboard and management API

This module is part of the native ESP-IDF firmware. The standalone Arduino sketch does not include it.

## Screens and source files

Open `http://192.168.50.1` while connected to the ESP32 hotspot. Menus switch between distinct screens, with browser back/forward support:

| Screen | Address | Features |
| --- | --- | --- |
| Overview | `/#/overview` | Live sharing state, RSSI history, uptime, client count and internet probe result |
| Devices | `/#/devices` | Search clients, friendly names, disconnect, saved rules, block/unblock and forget |
| Network | `/#/network` | Current router/hotspot IPs, gateway, DNS and configured bandwidth |
| Settings | `/#/settings` | Admin unlock, Wi-Fi credentials, hidden SSID, client limit, fallback channel, 20/40 MHz, power saving, sharing, restart and restore defaults |

`assets/index.html` contains the screen markup and accessible dialogs. `assets/styles.css` is offline responsive styling. Each script has one responsibility:

- `assets/js/navigation.js`: screen routing and active menu state.
- `assets/js/admin.js`: in-memory admin password, authenticated fetches, confirmation dialogs, restart state.
- `assets/js/devices.js`: live/saved device views and rule editing.
- `assets/js/settings.js`: settings forms, validation, save/restart and maintenance controls.
- `assets/app.js`: public status polling, summary metrics and signal history.

`web_dashboard.c` serves compressed assets and the public status API. `web_admin.c` implements authenticated edit endpoints. Persistence and validation are in `../settings/settings_store.c` and `../devices/device_policy.c`, not in the UI.

## Unlock editing

The repository contains only a public placeholder for the editing password. Before building, replace `REPEATER_ADMIN_PASSWORD` in `main/config/repeater_config.h` with a unique 8-63-character value, then use that password to unlock Settings. Never build or deploy with the placeholder.

The compiled password replaces the older generated admin password, including on devices with an old key saved in NVS. No flash erase is needed. Saved Wi-Fi settings and device rules remain intact. The password is never returned by the API or logged to serial.

The browser keeps the password in memory for this tab only. Reloading or selecting Lock editing requires unlocking again. The HTTP header remains named `X-Relay-Key` for compatibility, but now carries the password. Origin checks remain enabled. Local HTTP is intended for a trusted network, not public internet exposure.

## Network settings

- SSIDs: 1-32 UTF-8 bytes, without control characters.
- New WPA2 passwords: 8-63 bytes. A blank password field preserves the existing password. Passwords are never displayed or returned by the API. Open networks and enterprise authentication are not supported by this form.
- Maximum clients: 1-10 on the project's ESP32 target.
- Fallback channel: 1-11, used without the router connection. The connected upstream router determines the shared radio channel.
- Bandwidth: 20 or 40 MHz preference; actual negotiation/interference can limit throughput. 20 MHz remains the default.
- Power saving: default off; enabling modem sleep can increase forwarding latency.
- Internet sharing: disabling NAPT keeps the hotspot and dashboard available.

Save & restart validates all fields, commits the complete versioned settings blob to NVS, responds, then restarts after three seconds. All clients disconnect briefly. Saved settings become active only after restart. Invalid or failed writes do not change the current running configuration. Changing router credentials leaves the hotspot accessible even if the router connection fails. Keep track of any new hotspot password; a wrong/forgotten hotspot password can require access through the upstream LAN or serial recovery.

The IP subnet remains configured in `main/config/repeater_config.h`. Saved dashboard values override compiled Wi-Fi defaults after the first save. Restore network defaults replaces only the network settings with compiled defaults and restarts; device rules and the admin password remain saved. Restart alone preserves everything. An explicit full flash erase would remove saved settings and rules; it is not part of a normal upload.

## Devices

Up to 32 MAC-address rules are stored. Friendly names are local dashboard labels, not changes to device hostnames. Rules can be added for an offline MAC. A one-time disconnect can be followed by automatic reconnection; use Block for a persistent rule. Forget removes both the name and block state for that MAC.

Blocked clients are deauthenticated on association and checked again in the application loop. This is MAC-based admission management, not a packet firewall or identity guarantee: a client may associate briefly before deauthentication, and a new/spoofed private MAC bypasses its previous rule. Blocking your own client disconnects the dashboard; use another unblocked device or the router-side IP to unblock it. Read the confirmation before applying a block.

## API

| Route | Access | Result |
| --- | --- | --- |
| `GET /`, `/styles.css`, `/app.js`, `/js/*.js` | Public | Embedded offline assets |
| `GET /api/status` | Public | Current network snapshot, no secrets |
| `GET /api/settings` | Admin | Active settings without passwords |
| `POST /api/settings` | Admin | Save all network fields and schedule restart |
| `GET /api/clients` | Admin | Saved rules and capacity |
| `POST /api/client` | Admin | Save, forget or disconnect a MAC |
| `POST /api/system` | Admin | Restart or restore network defaults |

POST bodies must be flat JSON objects, at most 1536 bytes, with `Content-Type: application/json`. Duplicate fields, NULs, unexpected fields and incorrectly typed values are rejected. Password fields must be sent as strings; use an empty string to keep the saved value.

Settings body: `router_ssid`, `router_password`, `ap_ssid`, `ap_password` (strings), `hidden`, `sharing`, `power_save` (booleans), `max_clients`, `channel`, `bandwidth` (integers).

Client bodies:

```json
{"action":"save","mac":"aa:bb:cc:dd:ee:ff","name":"Living room TV","blocked":true}
{"action":"disconnect","mac":"aa:bb:cc:dd:ee:ff"}
{"action":"forget","mac":"aa:bb:cc:dd:ee:ff"}
```

System body: `{"action":"restart"}` or `{"action":"restore_network_defaults"}`. Network/system operations return 202 when accepted. While a restart is pending, further edits return 409. Bad credentials return 401; invalid fields return 400; NVS failures return 500.

Status fields include connection flags, SSIDs/IPs/DNS, `rssi`, `clients`, `max_clients`, `bandwidth_mhz`, `sharing_configured`, `power_save`, uptime and free heap. `internet_verified` is the latest ESP32 HTTP probe result, not a client speed or connectivity test. Names and block rules are fetched separately after unlocking. Live updates run every five seconds; the ESP32 internet probe still runs every thirty seconds.

## Threading and flash

The application initializes NVS, loads active settings and device rules, then starts Wi-Fi. After radio startup it validates the configured admin password and starts the server. Wi-Fi reads immutable active settings until restart.

The status handler copies context state under `ctx->lock`, releases it, then serializes and sends JSON. Device rules have their own mutex. No code holding the device-rule mutex acquires the application context mutex. Rule saves commit a candidate to NVS before replacing live state. Disconnect actions are deferred, and block enforcement also runs from the app loop. HTTP runs on a 10 KB task stack.

CMake runs `tools/pack_web_assets.py` during its real configure pass and tracks asset changes. Deterministic gzip assets are generated in the build directory, embedded in the app and sent with `Content-Encoding: gzip`. No CDN, Node build step, filesystem partition or separate filesystem upload is needed. Rebuild/flash after changing assets.

## Verification

```powershell
node tools/test_dashboard.mjs
idf.py build
idf.py -p COM3 flash monitor
```

The Node suite exercises shipped scripts through a minimal DOM harness: screens, admin lock/unlock, names and blocks, cancelled actions, form validation, password handling, preservation of unsaved edits, restart feedback, filtering and offline recovery. It does not test browser layout, NVS hardware or radio behavior.

On the board, verify: settings persist after a power cycle; wrong keys fail; passwords are absent from GET responses; each screen opens independently; rename/block/unblock work; blocked MACs are rejected after restart; invalid settings are rejected; the chosen client limit and radio settings take effect; changing upstream credentials retains local dashboard access; restoring defaults preserves rules/admin password; internet sharing still works. Keep a second unblocked client available when testing blocks.

Local UI preview: `python tools/preview_dashboard.py`. This binds to localhost and uses simulated data plus a preview-only key; it never reads real firmware state.
