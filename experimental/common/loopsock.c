/* loopsock.c: see loopsock.h. All of it runs on the game's own thread. */
#include "loopsock.h"

#include <stdio.h>
#include <stdlib.h>

#define SOCKS 6
#define QUEUED 64 /* packets waiting at a port: more are lost, as a real one's are */
typedef struct packet {
  struct packet *next;
  int n;
  uint16_t from;
#ifdef LOOP_FAR
  uint32_t ip;
#endif
  unsigned char b[];
} packet;
static struct { int open, n; uint16_t port; packet *first, *last; } L[SOCKS];

int loop_open(void) {
  for (int i = 0; i < SOCKS; ++i)
    if (!L[i].open) return L[i].open = 1, L[i].port = 0, i;
  return -1;
}

void net_fd_close(net_fd fd) {
  if (fd < 0 || fd >= SOCKS) return;
  for (packet *p = L[fd].first, *q; p; p = q) q = p->next, free(p);
  memset(&L[fd], 0, sizeof L[fd]);
}

static int taken(uint16_t port) {
  for (int i = 0; i < SOCKS; ++i)
    if (L[i].open && L[i].port == port) return 1;
  return 0;
}

int loop_bind(int fd, const struct sockaddr *a) {
  uint16_t port = ntohs(((const struct sockaddr_in *)a)->sin_port);
  if (port && taken(port)) return errno = EADDRINUSE, -1;
  if (!port)
    for (port = 50000; taken(port);) ++port;
  L[fd].port = port;
  return 0;
}

static void name_of(uint16_t port, struct sockaddr *a) {
  struct sockaddr_in *in = (struct sockaddr_in *)a;
  memset(in, 0, sizeof *in);
  in->sin_family = AF_INET, in->sin_port = htons(port), in->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
}
int loop_name(int fd, struct sockaddr *a) { return name_of(L[fd].port, a), 0; }

#ifdef LOOP_FAR
static void far_in(void) { /* what came from the others, to the ports it is for */
  unsigned char b[1500];
  uint32_t ip;
  uint16_t from, port;
  for (int n; (n = far_recv(&ip, &from, &port, b, sizeof b)) > 0;)
    for (int i = 0; i < SOCKS; ++i)
      if (L[i].open && L[i].port == port && L[i].n < QUEUED) {
        packet *p = malloc(sizeof *p + (size_t)n);
        if (!p) return;
        p->next = NULL, p->n = n, p->from = from, p->ip = ip;
        memcpy(p->b, b, (size_t)n);
        if (L[i].last) L[i].last->next = p;
        else L[i].first = p;
        L[i].last = p, L[i].n++;
      }
}
#endif

int loop_send(int fd, const void *b, size_t n, const struct sockaddr *to) {
  const struct sockaddr_in *in = (const struct sockaddr_in *)to;
  if (!L[fd].port) { /* (its first packet gives it a port, as a real one's does) */
    struct sockaddr_in any = { AF_INET };
    loop_bind(fd, (struct sockaddr *)&any);
  }
  if (ntohl(in->sin_addr.s_addr) >> 24 != 127) {
#ifdef LOOP_FAR
    far_send(ntohl(in->sin_addr.s_addr), ntohs(in->sin_port), L[fd].port, b, (int)n);
#endif
    return (int)n;
  }
  for (int i = 0; i < SOCKS; ++i)
    if (L[i].open && L[i].port == ntohs(in->sin_port) && L[i].n < QUEUED) {
      packet *p = malloc(sizeof *p + n);
      if (!p) break;
      p->next = NULL, p->n = (int)n, p->from = L[fd].port;
#ifdef LOOP_FAR
      p->ip = INADDR_LOOPBACK;
#endif
      memcpy(p->b, b, n);
      if (L[i].last) L[i].last->next = p;
      else L[i].first = p;
      L[i].last = p, L[i].n++;
    }
  return (int)n;
}

int loop_recv(int fd, void *b, size_t cap, struct sockaddr *from) {
#ifdef LOOP_FAR
  far_in();
#endif
  packet *p = fd >= 0 && fd < SOCKS ? L[fd].first : NULL;
  if (!p) return errno = EAGAIN, -1;
  if (!(L[fd].first = p->next)) L[fd].last = NULL;
  L[fd].n--;
  int n = p->n < (int)cap ? p->n : (int)cap;
  memcpy(b, p->b, (size_t)n);
  if (from) name_of(p->from, from);
#ifdef LOOP_FAR
  if (from) ((struct sockaddr_in *)from)->sin_addr.s_addr = htonl(p->ip);
#endif
  free(p);
  return n;
}

int loop_pton(const char *s, struct in_addr *a) {
  unsigned v[4];
  char end;
  if (sscanf(s, "%u.%u.%u.%u%c", v, v + 1, v + 2, v + 3, &end) != 4 || v[0] > 255 || v[1] > 255 || v[2] > 255 || v[3] > 255) return 0;
  a->s_addr = htonl(v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3]);
  return 1;
}

const char *loop_ntop(const struct in_addr *a, char *out, size_t n) {
  uint32_t v = ntohl(a->s_addr);
  snprintf(out, n, "%u.%u.%u.%u", (unsigned)(v >> 24), (unsigned)(v >> 16 & 255), (unsigned)(v >> 8 & 255), (unsigned)(v & 255));
  return out;
}

#ifdef LOOPSOCK_TEST /* gcc -DLOOPSOCK_TEST [-DLOOP_FAR] -Icommon common/loopsock.c -o /tmp/t && /tmp/t */
#include <assert.h>
#ifdef LOOP_FAR /* (every packet sent out comes back once, from 10.73.1.2, its ports swapped) */
static struct { int n; uint16_t port, from; unsigned char b[8]; } echo;
void far_send(uint32_t to, uint16_t port, uint16_t from_port, const void *b, int n) { assert(to == 0x0a490102), echo.n = n, echo.port = from_port, echo.from = port, memcpy(echo.b, b, (size_t)n); }
int far_recv(uint32_t *from, uint16_t *from_port, uint16_t *port, void *b, int cap) {
  int n = echo.n;
  if (n) *from = 0x0a490102, *from_port = echo.from, *port = echo.port, memcpy(b, echo.b, (size_t)n), echo.n = 0;
  return (void)cap, n;
}
#endif
int main(void) {
  struct sockaddr_in a = { AF_INET, htons(5000) }, from, b = { AF_INET, htons(5000) };
  int h = loop_open(), c = loop_open();
  char buf[8], ip[16];
  assert(loop_bind(h, (struct sockaddr *)&a) == 0 && loop_bind(c, (struct sockaddr *)&a) == -1);
  assert(loop_pton("127.0.0.1", &b.sin_addr) == 1 && !loop_pton("a.b", &b.sin_addr) && !strcmp(loop_ntop(&b.sin_addr, ip, 16), "127.0.0.1"));
  assert(loop_recv(h, buf, 8, NULL) == -1);
  loop_send(c, "one", 3, (struct sockaddr *)&b), loop_send(c, "two", 3, (struct sockaddr *)&b);
  assert(loop_recv(h, buf, 8, (struct sockaddr *)&from) == 3 && !memcmp(buf, "one", 3));
  loop_send(h, "back", 4, (struct sockaddr *)&from);
  assert(loop_recv(c, buf, 8, NULL) == 4 && !memcmp(buf, "back", 4));
  for (int i = 0; i < 200; ++i) loop_send(c, "x", 1, (struct sockaddr *)&b);
  int n = 0;
  while (loop_recv(h, buf, 8, NULL) > 0) ++n;
  assert(n == QUEUED);
#ifdef LOOP_FAR
  struct sockaddr_in far_ = { AF_INET, htons(27015) };
  loop_pton("10.73.1.2", &far_.sin_addr);
  loop_send(c, "far", 3, (struct sockaddr *)&far_);
  assert(loop_recv(h, buf, 8, NULL) == -1 && loop_recv(c, buf, 8, (struct sockaddr *)&from) == 3 && !memcmp(buf, "far", 3));
  assert(!strcmp(loop_ntop(&from.sin_addr, ip, 16), "10.73.1.2") && ntohs(from.sin_port) == 27015);
  loop_send(c, "near", 4, (struct sockaddr *)&b);
  assert(loop_recv(h, buf, 8, (struct sockaddr *)&from) == 4 && !strcmp(loop_ntop(&from.sin_addr, ip, 16), "127.0.0.1"));
#endif
  net_fd_close(h), assert(loop_open() == h && loop_recv(h, buf, 8, NULL) == -1);
  puts("ok");
}
#endif
