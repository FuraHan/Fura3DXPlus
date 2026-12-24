/* loopsock.h: the UDP calls net.c, vs_host.c and stun.c use, inside this machine: the consoles have no network, but FREE DRIVE and OPEN ROAM are a versus
 * game of one, hosted here and joined on 127.0.0.1. Force-included in place of src/netsock.h (NETSOCK_H is set by the Makefile). Nothing leaves the machine:
 * no network found (net_ifs), a packet to any other address is lost. With -DLOOP_FAR (the web build) far_* carry those packets (web/roomsock.c). */
#ifndef LOOPSOCK_H
#define LOOPSOCK_H
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>

struct in_addr { uint32_t s_addr; };
struct sockaddr { uint16_t sa_family; char sa_data[14]; };
struct sockaddr_in { uint16_t sin_family, sin_port; struct in_addr sin_addr; char sin_zero[8]; };
struct addrinfo { int ai_family, ai_socktype; struct sockaddr *ai_addr; struct addrinfo *ai_next; };
enum { AF_INET = 2, SOCK_DGRAM = 2, SOL_SOCKET = 1, SO_BROADCAST = 6 };
#define INADDR_ANY 0u
#define INADDR_LOOPBACK 0x7f000001u
#define INADDR_BROADCAST 0xffffffffu
#define INADDR_NONE 0xffffffffu

static inline uint32_t loop_swap32(uint32_t v) { const unsigned char *b = (const unsigned char *)&v; return (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
static inline uint16_t loop_swap16(uint16_t v) { const unsigned char *b = (const unsigned char *)&v; return (uint16_t)(b[0] << 8 | b[1]); }
#undef htonl
#undef ntohl
#undef htons
#undef ntohs
#define htonl loop_swap32
#define ntohl loop_swap32
#define htons loop_swap16
#define ntohs loop_swap16

typedef int net_fd;
typedef unsigned net_len;
typedef int net_ssize;
#define NET_NOFD (-1)
#define net_fd_ok(fd) ((fd) >= 0)
#define NET_SOCKOPT(p) (p)
static inline int net_sock_init(void) { return 0; }
static inline void net_fd_nonblock(net_fd fd) { (void)fd; }
static inline void net_fd_exclusive(net_fd fd) { (void)fd; }
#ifdef LOOP_FAR
int net_ifs(uint32_t *ip, uint32_t *mask, int max);
void far_send(uint32_t to, uint16_t port, uint16_t from_port, const void *b, int n); /* (addresses and ports in the machine's own byte order) */
int far_recv(uint32_t *from, uint16_t *from_port, uint16_t *port, void *b, int cap); /* the next packet that came, its length; 0: none */
#else
static inline int net_ifs(uint32_t *ip, uint32_t *mask, int max) { return (void)ip, (void)mask, (void)max, 0; }
#endif

int loop_open(void);
void net_fd_close(net_fd fd);
int loop_bind(int fd, const struct sockaddr *a);
int loop_name(int fd, struct sockaddr *a);
int loop_send(int fd, const void *b, size_t n, const struct sockaddr *to);
int loop_recv(int fd, void *b, size_t cap, struct sockaddr *from);
int loop_pton(const char *s, struct in_addr *a);
const char *loop_ntop(const struct in_addr *a, char *out, size_t n);
#define socket(af, type, proto) loop_open()
#define bind(fd, a, n) loop_bind(fd, a)
#define getsockname(fd, a, n) loop_name(fd, a)
#define sendto(fd, b, n, fl, to, tn) loop_send(fd, b, n, to)
#define recvfrom(fd, b, n, fl, from, fn) loop_recv(fd, b, n, from)
#define setsockopt(fd, l, o, v, n) ((void)(v), 0)
#define inet_pton(af, s, a) loop_pton(s, a)
#define inet_ntop(af, a, out, n) loop_ntop(a, out, n)
#define getaddrinfo(host, serv, hint, res) ((void)(hint), -1)
#define freeaddrinfo(res) ((void)(res))
#endif
