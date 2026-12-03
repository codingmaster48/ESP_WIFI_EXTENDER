#include "config/repeater_config.h"
#include "lwip/ip4_addr.h"

void repeater_config_ap_ip(esp_netif_ip_info_t *info)
{
    const uint8_t address[] = REPEATER_AP_ADDRESS;
    const uint8_t mask[] = REPEATER_AP_NETMASK;
    IP4_ADDR(&info->ip, address[0], address[1], address[2], address[3]);
    info->gw = info->ip;
    IP4_ADDR(&info->netmask, mask[0], mask[1], mask[2], mask[3]);
}

