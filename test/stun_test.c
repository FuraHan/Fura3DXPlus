/* stun_test.c: a relay that says no (src/stun.c): asked again a few times with a pause, then given up with the reason.
 * cc -g -fsanitize=address,undefined -Isrc test/stun_test.c -o /tmp/stun_test && /tmp/stun_test */
#include "../src/stun.c"
#include <assert.h>

uint32_t net_random32(void) { return (uint32_t)rand(); }

static unsigned char last[1400];
static int sent, kind;
static void out(const struct sockaddr_in *to, const unsigned char *b, int len) {
  (void)to;
  memcpy(last, b, (size_t)len), ++sent, kind = (b[0] << 8 | b[1]) & 0xf;
}
static void answer(turn_client *t, int code, double now) { /* the relay's answer to the last request: 0 yes */
  unsigned char b[64] = { 0 }, o[2048];
  struct sockaddr_in from;
  int n = 0, len = 20;
  put16(b, (unsigned)kind | (code ? 0x0110 : 0x0100));
  memcpy(b + 4, last + 4, 16);
  if (code) put16(b + 20, A_ERROR), put16(b + 22, 4), b[26] = (unsigned char)(code / 100), b[27] = (unsigned char)(code % 100), len = 28;
  else if (kind == ALLOCATE) put16(b + 20, A_RELAYED), put16(b + 22, 8), b[25] = 1, len = 32;
  put16(b + 2, (unsigned)(len - 20));
  turn_got(t, b, len, now, o, &n, &from);
}
static void begin(turn_client *t) {
  struct sockaddr_in a = { .sin_family = AF_INET };
  turn_start(t, &a, "u", "p", &a);
  turn_tick(t, 0, out), assert(kind == ALLOCATE), answer(t, 0, 0);
  assert(t->state == TURN_BINDING);
}

int main(void) {
  turn_client t;
  double now = 0;
  begin(&t);
  sent = 0;
  for (; now < 60 && t.state != TURN_FAILED; now += 0.016) { /* the host's channel refused each time */
    const int was = sent;
    turn_tick(&t, now, out);
    if (sent != was) answer(&t, 403, now);
  }
  assert(t.state == TURN_FAILED && sent == REFUSED_MAX && now > 3.9 && now < 10 && strstr(t.why, "403"));

  begin(&t);
  turn_tick(&t, 0, out), answer(&t, 403, 0);
  for (now = 0; now < 3; now += 0.016) { /* refused once, then taken: up, and the count starts again */
    const int was = sent;
    turn_tick(&t, now, out);
    if (sent != was) answer(&t, 0, now);
  }
  assert(t.state == TURN_READY && t.refused == 0);
  turn_tick(&t, now + BIND_REFRESH, out), assert(kind == CHANNEL_BIND), answer(&t, 500, now + BIND_REFRESH);
  sent = 0, turn_tick(&t, now + BIND_REFRESH + 14, out);
  assert(t.state == TURN_READY && !sent); /* (a channel that is up is not lost at the first no) */
  turn_tick(&t, now + BIND_REFRESH + 16, out);
  assert(sent == 1);
  puts("stun_test: all passed");
  return 0;
}
