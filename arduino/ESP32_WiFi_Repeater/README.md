# Arduino IDE version

Open `ESP32_WiFi_Repeater.ino` in this folder. This is a standalone alternative to the native ESP-IDF project; no original C source or CMake files need to be changed or copied into Arduino IDE.

## Install and select the board

1. In Arduino IDE Preferences, add this official Additional Boards Manager URL if ESP32 is not already available:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. Open Boards Manager and install **esp32 by Espressif Systems**, version **3.3.12** (the version used for this sketch's compile verification).
3. Select **ESP32 Dev Module** for the ESP32-WROOM-32 / DevKit board.
4. Select **4 MB flash**, the default partition scheme, and the board's port (previously **COM3**).
5. Open the `.ino`, click Verify, then Upload. Close any ESP-IDF/Arduino serial monitor that already has COM3 open before uploading. If the board does not enter upload mode automatically, hold BOOT when the uploader says Connecting and release once writing starts.
6. Open Serial Monitor at **115200 baud**.

No separate ESP-IDF library or third-party NAT library is needed. WiFi, HTTPClient, and the required ESP-IDF networking APIs are included in the ESP32 board package. Older cores or other board packages may lack the NAPT support required by this sketch.

## Configure and connect

Copy `src/config/RepeaterSecrets.example.h` to `src/config/RepeaterSecrets.h` and set the router and hotspot credentials there. The destination file is ignored by Git; do not commit real credentials.

The hotspot is hidden by default (`HIDDEN_HOTSPOT = true`). On your phone choose Add network / Other network, enter the SSID configured as `REPEATER_AP_SSID`, select WPA2-Personal, and enter the hotspot password from `src/config/RepeaterSecrets.h`. Set Hidden network to Yes if offered. Some devices display an unnamed hidden network; hiding the name does not hide radio activity.

Clients receive addresses on `192.168.50.0/24` with gateway `192.168.50.1`. The sketch copies the router's IPv4 DNS server into hotspot DHCP offers, checks for subnet overlap, and enables NAPT. If clients joined before DNS was ready, reconnect them to refresh their lease. If your router also uses this subnet, change both `AP_IP` and `LEASE_START` to another subnet.

## Behavior and validation

- Hidden hotspot, up to four clients, DHCP and IPv4 NAPT.
- Router reconnection attempts every ten seconds, indefinitely.
- 20 MHz Wi-Fi bandwidth and power saving disabled, matching the native version's radio adjustments.
- Status, client signal strength, DNS and disconnect-reason logs.
- An ESP32-only HTTP connectivity check every thirty seconds; this does not establish client connectivity.

After upload, wait for `NAPT: ENABLED`, connect a phone with mobile data disabled, and verify website/video access. Test router-off/router-on recovery. Hardware operation must be checked on your board; a successful compile alone cannot verify radio stability or internet speed. The single-radio throughput limitations remain.

Uploading this Arduino sketch replaces the firmware currently on the board, but does not delete or modify your native ESP-IDF source. You can restore the native firmware later with `idf.py -p COM3 flash` from the original project.

Official reference example: https://github.com/espressif/arduino-esp32/tree/master/libraries/WiFi/examples/WiFiExtender

## Developer layout

Keep this whole folder together when opening or copying the sketch. Arduino compiles the `.cpp` files recursively under `src/`; do not copy only the `.ino`.

| File or directory | Responsibility |
| --- | --- |
| `ESP32_WiFi_Repeater.ino` | Setup and loop coordination |
| `src/config/RepeaterConfig.h` | Safe credential fallbacks, hidden SSID, IP addresses and timing |
| `src/config/RepeaterSecrets.example.h` | Template for ignored local Wi-Fi credentials |
| `src/wifi/WifiConnection.h/.cpp` | Wi-Fi startup, events and reconnection |
| `src/sharing/InternetSharing.h/.cpp` | Subnet validation, DHCP DNS and NAPT |
| `src/diagnostics/Diagnostics.h/.cpp` | Serial status and HTTP connectivity checks |

Each module owns its private state. Wi-Fi callbacks update an atomic connection generation; the loop owns sharing changes and rejects HTTP results from an obsolete connection. The HTTP check can block for its configured timeout, as in the original sketch.

The native ESP-IDF equivalent is organized under `../../main/`; see `../../main/README.md`. The two firmware versions have independent configuration files and build systems. A web page is planned separately and is not part of this restructuring.
