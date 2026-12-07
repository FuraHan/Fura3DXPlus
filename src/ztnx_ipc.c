#include "ztnx_ipc.h"

#include <stdio.h>
#include <string.h>

#ifdef __SWITCH__
#include <switch.h>

#define ZTNX_CTL_SERVICE    "ztnx:ctl"
#define ZTNX_CTL_VERSION    1u
#define ZTNX_CTL_CONNECTED  2u
#define ZTNX_CTL_FLAG_MITM  1u
#define ZTNX_CTL_MAX_PEERS  32
#define ZTNX_CTL_PEER_LEAF  0u

typedef struct {
  uint32_t version;
  uint32_t state;
  uint8_t  ipv4[4];
  uint32_t peers;
  uint32_t peers_up;
  uint32_t flags;
  uint32_t memory_kb;
  uint32_t system_free_kb;
  uint32_t engine_stalled_s;
  uint32_t net_status;
  uint64_t node;
  uint64_t nwid;
  uint32_t truncated;
  uint32_t reserved;
} ztnx_ctl_status_t;

typedef struct {
  uint64_t address;
  int32_t  latency_ms;
  uint32_t last_rx_ms;
  uint8_t  path_ip[4];
  uint16_t path_port;
  uint8_t  role;
  uint8_t  direct;
  uint8_t  version[3];
  uint8_t  reserved;
  uint8_t  ipv4[4];
  char     name[32];
} ztnx_ctl_peer_t;

_Static_assert(sizeof(ztnx_ctl_status_t) == 64, "ztnx_ctl_status_t size mismatch");
_Static_assert(sizeof(ztnx_ctl_peer_t) == 64, "ztnx_ctl_peer_t size mismatch");

/* Ask Atmosphère sm (TIPC cmd 65100, HasService) whether ztnx:ctl is registered
 * so smGetService never blocks waiting for a sysmodule that isn't installed. */
static int ztnx_service_exists(void) {
  u8 has = 0;
  SmServiceName sn = smEncodeName(ZTNX_CTL_SERVICE);
  Result rc = tipcDispatchInOut(smGetServiceSessionTipc(), 65100, sn, has);
  return R_SUCCEEDED(rc) && (has & 1);
}

int ztnx_get_ipv4(uint32_t *ip_be, char ip_str[16], int *peers_up) {
  if (ip_be) *ip_be = 0;
  if (ip_str) ip_str[0] = 0;
  if (peers_up) *peers_up = 0;
  if (!ztnx_service_exists()) return 0;

  Service s;
  if (R_FAILED(smGetService(&s, ZTNX_CTL_SERVICE))) return 0;
  ztnx_ctl_status_t st;
  memset(&st, 0, sizeof st);
  Result rc = serviceDispatchImpl(&s, 0, NULL, 0, &st, sizeof st, (SfDispatchParams){ 0 });
  serviceClose(&s);
  if (R_FAILED(rc)) return 0;

  if (st.version != ZTNX_CTL_VERSION || st.state != ZTNX_CTL_CONNECTED || !(st.flags & ZTNX_CTL_FLAG_MITM))
    return 0;

  uint32_t be = 0;
  memcpy(&be, st.ipv4, 4);
  if (be == 0) return 0;
  if (ip_be) *ip_be = be;
  if (ip_str) snprintf(ip_str, 16, "%u.%u.%u.%u", st.ipv4[0], st.ipv4[1], st.ipv4[2], st.ipv4[3]);
  if (peers_up) *peers_up = (int)st.peers_up;
  return 1;
}

int ztnx_get_peers(uint32_t *ips_be, int max_peers) {
  if (!ips_be || max_peers <= 0) return 0;
  if (!ztnx_service_exists()) return 0;

  Service s;
  if (R_FAILED(smGetService(&s, ZTNX_CTL_SERVICE))) return 0;
  ztnx_ctl_peer_t peers[ZTNX_CTL_MAX_PEERS];
  memset(peers, 0, sizeof peers);
  u32 count = 0;
  Result rc = serviceDispatchImpl(&s, 4, NULL, 0, &count, sizeof count,
      (SfDispatchParams){
        .buffer_attrs = { SfBufferAttr_HipcMapAlias | SfBufferAttr_Out },
        .buffers = { { peers, sizeof peers } },
      });
  serviceClose(&s);
  if (R_FAILED(rc) || count == 0) return 0;

  int lim = count > ZTNX_CTL_MAX_PEERS ? ZTNX_CTL_MAX_PEERS : (int)count;
  int out = 0;
  for (int i = 0; i < lim && out < max_peers; ++i) {
    if (peers[i].role != ZTNX_CTL_PEER_LEAF) continue;
    uint32_t be = 0;
    memcpy(&be, peers[i].ipv4, 4);
    if (be == 0) continue;
    int dup = 0;
    for (int j = 0; j < out; ++j) if (ips_be[j] == be) { dup = 1; break; }
    if (!dup) ips_be[out++] = be;
  }
  return out;
}

#else

int ztnx_get_ipv4(uint32_t *ip_be, char ip_str[16], int *peers_up) {
  if (ip_be) *ip_be = 0;
  if (ip_str) ip_str[0] = 0;
  if (peers_up) *peers_up = 0;
  return 0;
}

int ztnx_get_peers(uint32_t *ips_be, int max_peers) {
  (void)ips_be;
  (void)max_peers;
  return 0;
}

#endif
