/* Non-blocking Nintendo Switch IPC client for the zerotier-nx sysmodule ("ztnx:ctl").
 * Compiled as clean no-op stubs on non-Switch platforms. Pure MIT C using libnx only. */
#ifndef ZTNX_IPC_H
#define ZTNX_IPC_H

#include <stdint.h>

/* Queries zerotier-nx status without blocking if the sysmodule is not running.
 * Returns 1 when connected with MITM active and a valid non-zero IPv4 address.
 * ip_be receives the IPv4 in network byte order (optional, may be NULL).
 * ip_str receives dotted-quad string (optional, may be NULL).
 * peers_up receives number of peers with direct paths (optional, may be NULL). */
int ztnx_get_ipv4(uint32_t *ip_be, char ip_str[16], int *peers_up);

/* Queries zerotier-nx for online leaf peers with known IPv4 addresses (network byte order).
 * Returns count written to ips_be (0 when zerotier-nx is absent or has no known leaf peers). */
int ztnx_get_peers(uint32_t *ips_be, int max_peers);

#endif
