/* roomsock.c: the other players of this web host, for common/loopsock.c (LOOP_FAR). serve.py gives the page an address (10.73.x.y) and passes packets on; to
 * net.c and vs_host.c it is a LAN. All of it runs on the game's own thread, a worker: the socket is that worker's, and its packets come in between two frames.
 * A packet: address (4 bytes: to whom going out, from whom coming in), port to, port from, the game's bytes. */
#include <emscripten.h>

#include "loopsock.h"
#include "net.h"

EM_JS(void, room_open, (void), {
  const room = globalThis.Room = { ip: 0, came: [], ws: null }, me = crypto.randomUUID(); // (the same address after a lost connection)
  let wait = 1;
  const go = () => {
    const ws = room.ws = new WebSocket(location.origin.replace("http", "ws") + "/room?" + me);
    ws.binaryType = "arraybuffer";
    ws.onmessage = ({ data }) => {
      if (typeof data === "string") room.ip = data.split(".").reduce((n, x) => n * 256 + +x, 0), wait = 1, console.log("room: this player is " + data);
      else if (room.came.length < 512) room.came.push(new Uint8Array(data)); // (a game that loads for seconds: the rest is lost, as on a real network)
    };
    ws.onclose = () => {
      if (room.ip) console.log("room: the connection to the host is lost");
      room.ip = 0, setTimeout(go, wait * 1000), wait = Math.min(wait * 2, 30);
    };
  };
  go();
});
EM_JS(unsigned, room_ip, (void), { return Room.ip; });
EM_JS(void, room_send, (const unsigned char *b, int n), {
  if (Room.ip && Room.ws.bufferedAmount < 16384) Room.ws.send(HEAPU8.slice(b, b + n)); // (a slow way out: lost too, a late race packet is worth nothing)
});
EM_JS(int, room_recv, (unsigned char *b, int cap), {
  const p = Room.came.shift();
  if (!p) return 0;
  HEAPU8.set(p.subarray(0, cap), b);
  return Math.min(p.length, cap);
});

int net_ifs(uint32_t *ip, uint32_t *mask, int max) {
  uint32_t me = room_ip();
  if (!me || max < 1) return 0;
  return ip[0] = me, mask[0] = 0xffff0000u, 1;
}

void far_send(uint32_t to, uint16_t port, uint16_t from_port, const void *b, int n) {
  unsigned char p[8 + 1500];
  if (to >> 16 != (10 << 8 | 73) || n < 1 || n > 1500) return;
  if ((to & 0xffff) == 0xffff && port != NET_PORT) return; /* (the LAN search tries ten ports; each page has its own, so a host is always on the first) */
  p[0] = (unsigned char)(to >> 24), p[1] = (unsigned char)(to >> 16), p[2] = (unsigned char)(to >> 8), p[3] = (unsigned char)to;
  p[4] = (unsigned char)(port >> 8), p[5] = (unsigned char)port, p[6] = (unsigned char)(from_port >> 8), p[7] = (unsigned char)from_port;
  memcpy(p + 8, b, (size_t)n);
  room_send(p, n + 8);
}

int far_recv(uint32_t *from, uint16_t *from_port, uint16_t *port, void *b, int cap) {
  unsigned char p[8 + 1500];
  int n = room_recv(p, sizeof p) - 8;
  if (n < 1) return 0;
  *from = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
  *port = (uint16_t)(p[4] << 8 | p[5]), *from_port = (uint16_t)(p[6] << 8 | p[7]);
  return memcpy(b, p + 8, (size_t)(n < cap ? n : cap)), n < cap ? n : cap;
}
