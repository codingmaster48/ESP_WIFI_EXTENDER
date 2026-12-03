#include "InternetSharing.h"
#include <WiFi.h>
#include <esp_netif.h>
#include <dhcpserver/dhcpserver.h>

#if !CONFIG_LWIP_IP_FORWARD || !CONFIG_LWIP_IPV4_NAPT
#error "Install esp32 by Espressif Systems 3.3.12 with IPv4 forwarding/NAPT support."
#endif

namespace InternetSharing {
namespace {
bool sharingEnabled = false;
IPAddress advertisedDNS;
}
bool disable() {
  if (!sharingEnabled) return true;
  if (!WiFi.AP.enableNAPT(false)) {
    Serial.println("Could not disable NAPT; will retry.");
    return false;
  }
  sharingEnabled = false;
  return true;
}

bool configure() {
  esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  esp_netif_t *ap = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
  esp_netif_ip_info_t upstream = {}, local = {};
  if (!sta || !ap || esp_netif_get_ip_info(sta, &upstream) != ESP_OK ||
      esp_netif_get_ip_info(ap, &local) != ESP_OK) return false;
  if ((upstream.ip.addr & upstream.netmask.addr) == (local.ip.addr & upstream.netmask.addr) ||
      (upstream.ip.addr & local.netmask.addr) == (local.ip.addr & local.netmask.addr)) {
    Serial.println("Router/AP subnets overlap. Change AP_IP and LEASE_START in RepeaterConfig.h.");
    return false;
  }
  esp_netif_dns_info_t dns = {};
  if (esp_netif_get_dns_info(sta, ESP_NETIF_DNS_MAIN, &dns) != ESP_OK ||
      dns.ip.type != ESP_IPADDR_TYPE_V4 || !dns.ip.u_addr.ip4.addr) {
    Serial.println("Waiting for router IPv4 DNS.");
    return false;
  }
  esp_err_t err = esp_netif_dhcps_stop(ap);
  if (err != ESP_OK && err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) return false;
  err = esp_netif_set_dns_info(ap, ESP_NETIF_DNS_MAIN, &dns);
  uint8_t offer = OFFER_DNS;
  if (err == ESP_OK) {
    err = esp_netif_dhcps_option(ap, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER,
                                &offer, sizeof(offer));
  }
  esp_err_t startError = esp_netif_dhcps_start(ap);
  if (err != ESP_OK || startError != ESP_OK) {
    Serial.printf("DHCP DNS error: %s / %s\n", esp_err_to_name(err), esp_err_to_name(startError));
    return false;
  }
  if (esp_netif_set_default_netif(sta) != ESP_OK) return false;
  advertisedDNS = IPAddress(dns.ip.u_addr.ip4.addr);
  sharingEnabled = WiFi.AP.enableNAPT(true);
  Serial.printf("NAPT: %s, hotspot DNS: %s\n", sharingEnabled ? "ENABLED" : "FAILED",
                advertisedDNS.toString().c_str());
  return sharingEnabled;
}

bool enabled() { return sharingEnabled; }
IPAddress dns() { return advertisedDNS; }
} // namespace InternetSharing
