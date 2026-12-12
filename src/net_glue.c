#include "tusb.h"
#include "class/net/net_device.h"
#include "lwip/etharp.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/sys.h"
#include "netif/ethernet.h"
#include "stm32l4xx_hal.h"
#include <string.h>

uint8_t tud_network_mac_address[6] = {0x02, 0x53, 0x54, 0x4D, 0x33, 0x01};

static struct netif *usbNetif;

static err_t usb_link_output(struct netif *netif, struct pbuf *packet) {
  (void)netif;
  if (packet->tot_len > CFG_TUD_NET_MTU ||
      !tud_network_can_xmit(packet->tot_len)) {
    return ERR_MEM;
  }
  tud_network_xmit(packet, packet->tot_len);
  return ERR_OK;
}

err_t netif_init_cb(struct netif *netif) {
  usbNetif = netif;
  netif->name[0] = 'u';
  netif->name[1] = 's';
  netif->output = etharp_output;
  netif->linkoutput = usb_link_output;
  netif->mtu = 1500;
  netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_LINK_UP;
  netif->hwaddr_len = sizeof(tud_network_mac_address);
  memcpy(netif->hwaddr, tud_network_mac_address, sizeof(tud_network_mac_address));
  netif->hwaddr[5] ^= 0x01;
  return ERR_OK;
}

bool tud_network_recv_cb(const uint8_t *src, uint16_t size) {
  if (usbNetif == NULL || size == 0) {
    return false;
  }

  struct pbuf *packet = pbuf_alloc(PBUF_RAW, size, PBUF_POOL);
  if (packet == NULL) {
    return false;
  }
  if (pbuf_take(packet, src, size) != ERR_OK) {
    pbuf_free(packet);
    return false;
  }

  err_t result = usbNetif->input(packet, usbNetif);
  if (result != ERR_OK) {
    pbuf_free(packet);
  }
  tud_network_recv_renew();
  return true;
}

uint16_t tud_network_xmit_cb(uint8_t *dst, void *ref, uint16_t arg) {
  const struct pbuf *packet = ref;
  if (packet == NULL || arg > packet->tot_len) {
    return 0;
  }
  return pbuf_copy_partial(packet, dst, arg, 0);
}

void tud_network_init_cb(void) {
  if (usbNetif != NULL) {
    netif_set_link_up(usbNetif);
  }
}

u32_t sys_now(void) {
  return HAL_GetTick();
}
