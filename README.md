# ESP32 Wi-Fi Internet Sharing (ESP-IDF)

Firmware for ESP32 DevKit / ESP32-WROOM-32 using simultaneous Wi-Fi station and access-point mode. The ESP32 connects to a router and shares that connection with up to four hotspot clients through IPv4 NAPT. Clients use a separate subnet; this is not a transparent Wi-Fi bridge.

## Source layout

The native firmware is organized by function under `main/`. Start with [main/README.md](main/README.md) for the module map and execution flow. The separate Arduino version is in [arduino/ESP32_WiFi_Repeater](arduino/ESP32_WiFi_Repeater/README.md).

## Configuration

For native ESP-IDF, copy `main/config/repeater_secrets.example.h` to the ignored `main/config/repeater_secrets.h` and set your Wi-Fi credentials there. For Arduino, copy `arduino/ESP32_WiFi_Repeater/src/config/RepeaterSecrets.example.h` to the ignored `RepeaterSecrets.h` beside `RepeaterConfig.h`. Keep real credentials only in these ignored files. After first boot, use the dashboard Settings screen to save overrides in NVS. The hotspot address and gateway are `192.168.50.1`, with subnet mask `255.255.255.0`.

The router subnet must not overlap `192.168.50.0/24`. If it does, change `REPEATER_AP_ADDRESS` and `REPEATER_AP_NETMASK` in `main/config/repeater_config.h` (the gateway follows the AP address). Firmware detects overlap and leaves sharing disabled with an error log.

ESP-IDF 5.3.1 supports the public `esp_netif_napt_enable()` API used here. These settings are enabled in `sdkconfig.defaults`:

```ini
CONFIG_LWIP_IP_FORWARD=y
CONFIG_LWIP_IPV4_NAPT=y
```

## Connecting to the hidden hotspot

The ESP32 hotspot does not broadcast its name (`ssid_hidden = 1`). On your phone, choose **Add network** or **Other network**, enter the SSID configured as `REPEATER_AP_SSID`, select **WPA2-Personal / WPA2-PSK**, and enter the configured hotspot password. If your phone offers **Hidden network**, set it to **Yes**. DHCP and internet sharing work as before.

Some devices may show an unnamed hidden network, and a previously saved network can still appear. Hiding the SSID does not make the radio undetectable.

## Behavior

- Both Wi-Fi interfaces are configured before the radio starts.
- AP readiness follows actual AP start/stop events.
- DHCP provides hotspot clients with addresses and advertises the router-provided IPv4 DNS server once available.
- NAPT is enabled on the AP after the router connection, DNS setup, and subnet check succeed.
- Router disconnection disables NAPT and clears the ESP32 connectivity result. After five immediate retries, another retry batch begins after a ten-second delay.
- Status is printed every ten seconds, including while disconnected. The AP channel follows the upstream router once connected.
- An HTTP GET to `http://example.com` checks the ESP32's own connectivity every thirty seconds while connected. This does not verify internet access from hotspot clients.

Clients that connect before upstream DNS is configured, or retain an old DNS lease after an upstream change, may need to disconnect and reconnect to refresh DHCP information. No local DNS proxy is implemented.

## Build and flash

Use an ESP-IDF 5.3.1 terminal:

```powershell
cd E:\ESP32_WiFi_Repeater_IDF
idf.py build
idf.py -p COMx flash monitor
```

Replace `COMx` with the board's serial port. Serial monitor speed is 115200 baud.

## Hardware verification

1. Confirm logs show a router IP, `Hotspot DNS`, and `NAPT enabled: internet sharing ready`.
2. Connect a phone or laptop to the hotspot using the password configured in `main/config/repeater_config.h`. Disable phone mobile data or other network connections during testing.
3. Verify the client receives a `192.168.50.x` address, gateway `192.168.50.1`, and the DNS server shown in the log.
4. Open an HTTPS website from that client. The ESP32's `ESP32 internet test: VERIFIED` message alone is insufficient.
5. Turn the upstream router off, verify sharing becomes disabled, then restore it. Confirm automatic reconnection and client browsing recovery. Reconnect the client if its DNS lease changed.
6. If DNS lookup fails, check the advertised DNS address and upstream connectivity. If the subnet-overlap error appears, change the AP subnet and rebuild.

## Limitations

The ESP32 shares one 2.4 GHz radio between its upstream connection and hotspot. Throughput and range depend on placement, signal quality, and traffic; this firmware is intended for light use. IPv6 forwarding and seamless roaming are not implemented. The dashboard supports authenticated network settings and MAC-based client management.

## Diagnosing unstable client connections

The firmware disables STA modem sleep and uses 20 MHz bandwidth on both interfaces. This increases power consumption and may reduce peak throughput, but avoids power-save latency and limits channel width. Status logs include each client's RSSI and the advertised DNS server; disconnect logs identify the client and reason code.

A client disconnect with reason 3 means leaving; it does not establish whether the cause is poor reception, client network switching, or failed internet validation. First test with the ESP32 near the router and the client near the ESP32. Temporarily disable mobile-data/Wi-Fi automatic switching on the client. Check website access and DNS from the client, not only the ESP32 HTTP test.

From a Windows laptop connected to the hotspot, run `ipconfig /all`, `ping 192.168.50.1`, `ping 1.1.1.1`, and `nslookup example.com`. A failed ping alone is not conclusive because ICMP may be filtered. Record the advertised DNS, client RSSI, and disconnect reason alongside browsing results.

## Mobile web dashboard

After flashing the native ESP-IDF firmware, connect to the hidden hotspot and open **http://192.168.50.1** in your browser. The dashboard is self-contained and works without internet access, with separate Overview, Devices, Network and Settings screens. It shows sharing/connection state, router and client RSSI, client MAC addresses, DNS, IP addresses, uptime and free heap. Refresh, pause/resume and MAC-address filtering work locally. The signal chart collects live samples while the page is open; it is not a speed test.

HTML, CSS and JavaScript are separate under `main/web/assets/`. The HTTP server and status API are in `main/web/web_dashboard.c`; authenticated settings and device controls are in `main/web/web_admin.c`. Replace the `REPEATER_ADMIN_PASSWORD` placeholder in `main/config/repeater_config.h` with a unique value before building and flashing. Settings and device rules survive restarts. See [the web module guide](main/web/README.md) for routes, preview instructions and limitations. This dashboard is currently in the native ESP-IDF firmware; the separate Arduino sketch is unchanged.
