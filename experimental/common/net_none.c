/* net_none.c: no network on the consoles: the calls of http.c, nat.c, punch.c and ztnx_ipc.c, all "nothing" (net.c and vs_host.c are the real ones, on loopsock.c) */
#include "http.h"
#include "nat.h"
#include "punch.h"
#include "ztnx_ipc.h"
void http_drop(int slot) {  }
int http_gate(int *need) { return 0; }
int http_last_why(void) { return 0; }
int http_off(void) { return 0; }
int http_poll(int slot, int *status, const char **body, size_t *len) { return -1; }
void http_set_build(int build) {  }
int http_start(int slot, const char *url, const char *ctype, const void *body, size_t len) { return -1; }
int http_start_auth(int slot, const char *url, const char *auth, const char *ctype, const void *body, size_t len) { return -1; }
const char *http_why_text(int why) { return "NO NETWORK"; }
void nat_close(void) {  }
int nat_local_ip(char out[16]) { return 0; }
void nat_open(int port) {  }
const nat_info *nat_status(void) { static nat_info i; return &i; }
void punch_host(const char *code, const char *ip, int port, const char *lan, int lan_port) {  }
void punch_join(const char *code, const char *ip, int port) {  }
int punch_poll(double now, punch_answer *a) { return 0; }
void punch_relay(const char *code) {  }
int punch_resolve(const char *name, char ip[16]) { return 0; }
void punch_server(const char *url, const char *token, const short name[5], int maker, int car) {  }
int punch_take_joiner(char ip[16], int *port) { return 0; }
void punch_unhost(void) {  }
int ztnx_get_ipv4(uint32_t *ip_be, char ip_str[16], int *peers_up) { return 0; }
