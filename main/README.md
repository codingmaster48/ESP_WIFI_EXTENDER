# Native ESP-IDF developer guide

Start with `main.c`, then read `app/repeater_app.c`. Public module headers describe their API and locking requirements. All files are part of the ESP-IDF `main` component; they are separated by responsibility, not turned into separate libraries unnecessarily.

```text
main/
  main.c                         ESP-IDF entry point
  CMakeLists.txt                 Explicit list of module source files
  config/
    repeater_config.h            Safe fallback credentials, hotspot options, IP and timing
    repeater_secrets.example.h   Template for ignored local Wi-Fi credentials
    repeater_config.c            Builds the AP IP configuration
  app/
    repeater_app.h/.c            Startup and periodic application loop
    repeater_context.h/.c        Shared runtime state and mutex initialization
  settings/
    settings_store.h/.c         Validated NVS settings and configured admin password
  devices/
    device_policy.h/.c          Saved names, MAC blocklist and disconnects
  storage/
    storage_init.h/.c            NVS initialization and recovery
  wifi/
    wifi_manager.h/.c            STA/AP startup, events, radio settings, reconnects
  sharing/
    internet_sharing.h/.c        DHCP DNS, subnet-overlap check and NAPT lifecycle
  web/
    web_dashboard.h/.c          HTTP server and public status API
    web_admin.h/.c              Authenticated edit endpoints
    assets/index.html          Mobile-first dashboard markup
    assets/styles.css          Offline responsive styling
    assets/app.js              Live updates, filtering and signal chart
  diagnostics/
    network_status.h/.c          Router/client/DNS status logging
    connectivity_check.h/.c      ESP32-only HTTP connectivity probe
```

## Execution flow

1. `app_main()` calls `repeater_app_run()`.
2. Initialize NVS, load settings/device rules, and initialize the application-owned context/mutex.
3. Configure both Wi-Fi interfaces from active settings, register events, start the radio, validate the admin password, and start the dashboard.
4. Wi-Fi events update connection state and disable sharing after a lost connection.
5. The application loop services delayed reconnects and enables DNS/NAPT when both interfaces are ready and subnets do not overlap.
6. Print status every ten seconds and run the ESP32 HTTP check every thirty seconds while connected.

## State and concurrency

There is one static `repeater_context_t` owned by the application; it outlives all event callbacks. It contains network interface handles, retry state, connection flags and verification results. Modules receive an explicit pointer, rather than accessing unrelated global variables.

After startup, access context fields only while holding `ctx->lock`. Functions ending in `_locked` require the caller to hold that mutex and do not acquire it again. The Wi-Fi callback acquires the same lock as the app loop. Do not call a locking wrapper while already holding this nonrecursive mutex.

The HTTP probe runs outside the mutex because it can block. The app records the connection generation before probing and checks it afterward; a result from a disconnected/replaced connection is discarded. Never move HTTP work into an event callback.

The existing boot failure behavior is preserved: critical ESP-IDF initialization failures use `ESP_ERROR_CHECK`. NVS recovery can erase incompatible/exhausted NVS, as before. There is no stop/deinitialization API because the firmware runs for the lifetime of the board.

## Where to make changes

| Change | Location |
| --- | --- |
| Local router/hotspot credentials | Copy `config/repeater_secrets.example.h` to ignored `config/repeater_secrets.h` |
| Persistent setting validation/storage | `settings/settings_store.c` |
| Saved device rules and blocking | `devices/device_policy.c` |
| Hidden hotspot, client limit, AP subnet, retry/status intervals | `config/repeater_config.h` |
| Radio bandwidth or power saving | `wifi/wifi_manager.c` |
| Reconnection/event behavior | `wifi/wifi_manager.c` |
| DHCP DNS or NAT behavior | `sharing/internet_sharing.c` |
| Log fields | `diagnostics/network_status.c` |
| Internet probe implementation | `diagnostics/connectivity_check.c` |
| Task scheduling/startup order | `app/repeater_app.c` |

When adding a module, put its `.h` and `.c` in a descriptive subdirectory, expose a small API, and register the `.c` in `main/CMakeLists.txt`. Include headers using paths relative to `main/`, such as `wifi/wifi_manager.h`. Do not include `.c` files or duplicate credentials across modules.

The `web/` module serves the dashboard and `/api/status`. It copies status under the context lock, releases the lock, and then serializes JSON and sends HTTP responses. Never send responses while holding the network-state mutex. UI assets are compressed and embedded by CMake, so edits require rebuilding and flashing. Active settings are immutable until restart; the web module validates and persists candidates before scheduling a restart. Device-rule synchronization is separate from the context lock. See `web/README.md` for the API and offline preview.

## Build and verify

From the project root in an ESP-IDF 5.3.1 terminal:

```powershell
idf.py build
idf.py -p COM3 flash monitor
```

Validate hidden-network joining, DHCP address/DNS, client browsing, and router-off/router-on recovery after flashing. Compile success verifies the source/module integration, not on-device networking. Real credentials belong only in the ignored local secrets header; tracked files use placeholders. The hidden hotspot, NAPT/DNS logic, retry policy, 20 MHz bandwidth and disabled power saving are otherwise preserved. Log tags identify the module.
