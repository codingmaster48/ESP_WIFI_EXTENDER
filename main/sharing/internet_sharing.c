#include "sharing/internet_sharing.h"
#include "settings/settings_store.h"
#include "esp_log.h"
#include "dhcpserver/dhcpserver.h"

#if !CONFIG_LWIP_IP_FORWARD || !CONFIG_LWIP_IPV4_NAPT
#error "Wi-Fi sharing requires CONFIG_LWIP_IP_FORWARD and CONFIG_LWIP_IPV4_NAPT"
#endif

static const char *TAG = "internet_sharing";

void internet_sharing_disable_locked(repeater_context_t *ctx)
{
    if (ctx->napt_enabled) {
        esp_err_t err = esp_netif_napt_disable(ctx->ap_netif);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "NAPT disable failed: %s", esp_err_to_name(err));
            return;
        }
        ctx->napt_enabled = false;
    }
}

void internet_sharing_update_locked(repeater_context_t *ctx)
{
    if (!ctx->sta_connected || !ctx->ap_started || !settings_active()->sharing) {
        internet_sharing_disable_locked(ctx);
        return;
    }
    if (ctx->napt_enabled && ctx->dns_ready) return;

    esp_netif_ip_info_t upstream, local;
    if (esp_netif_get_ip_info(ctx->sta_netif, &upstream) != ESP_OK ||
        esp_netif_get_ip_info(ctx->ap_netif, &local) != ESP_OK) return;
    // Test both masks to detect overlaps even when subnet sizes differ.
    if ((upstream.ip.addr & upstream.netmask.addr) == (local.ip.addr & upstream.netmask.addr) ||
        (upstream.ip.addr & local.netmask.addr) == (local.ip.addr & local.netmask.addr)) {
        ESP_LOGE(TAG, "Router and hotspot subnets overlap; change REPEATER_AP_ADDRESS in config/repeater_config.h");
        internet_sharing_disable_locked(ctx);
        return;
    }

    if (!ctx->dns_ready) {
        esp_netif_dns_info_t dns = {0};
        esp_err_t err = esp_netif_get_dns_info(ctx->sta_netif, ESP_NETIF_DNS_MAIN, &dns);
        if (err != ESP_OK || dns.ip.type != ESP_IPADDR_TYPE_V4 || dns.ip.u_addr.ip4.addr == 0) {
            ESP_LOGW(TAG, "Waiting for upstream IPv4 DNS");
            return;
        }
        err = esp_netif_dhcps_stop(ctx->ap_netif);
        if (err != ESP_OK && err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) return;
        err = esp_netif_set_dns_info(ctx->ap_netif, ESP_NETIF_DNS_MAIN, &dns);
        uint8_t offer = OFFER_DNS;
        if (err == ESP_OK) {
            err = esp_netif_dhcps_option(ctx->ap_netif, ESP_NETIF_OP_SET,
                                        ESP_NETIF_DOMAIN_NAME_SERVER, &offer, sizeof(offer));
        }
        esp_err_t start_err = esp_netif_dhcps_start(ctx->ap_netif);
        if (err != ESP_OK || start_err != ESP_OK) {
            ESP_LOGE(TAG, "DHCP DNS setup failed: %s / %s",
                     esp_err_to_name(err), esp_err_to_name(start_err));
            return;
        }
        ctx->dns_ready = true;
        ESP_LOGI(TAG, "Hotspot DNS: " IPSTR "; existing clients may need to reconnect",
                 IP2STR(&dns.ip.u_addr.ip4));
    }
    esp_err_t err = esp_netif_napt_enable(ctx->ap_netif);
    if (err == ESP_OK) {
        ctx->napt_enabled = true;
        ESP_LOGI(TAG, "NAPT enabled: internet sharing ready");
    } else {
        ESP_LOGE(TAG, "NAPT enable failed: %s", esp_err_to_name(err));
    }
}

