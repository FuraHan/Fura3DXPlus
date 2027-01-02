# LAN and online versus between Switch, PC and Android

How a Nintendo Switch races against PC (Linux, Windows, macOS) and Android, what had to be fixed for it, and how to bring the fixes to another Super3DX+ fork.

All of it keeps upstream's `WV\x01` UDP protocol. The `VS_BUILD` number does not have to change.

## 1. Overview

Super3DX+ forks already share the network code: `src/net.c`, `src/vs_host.c` and `tools/vs_server.py`. It sends the arcade cabinet's own `SLxPacket` (`0x278` bytes) over UDP, in little-endian order on every platform.

**Use the Switch's normal sockets (`bsd:u`, `nifm`), and leave `ldn` / `ldn_mitm` alone:**

- Horizon OS gives homebrew a full set of UDP and TCP sockets, taken from FreeBSD.
- Packets go straight to the PC, the router or the relay and never touch Nintendo's servers. That also works on Atmosphère with DNS MITM, Exosphère or Incognito on.
- `ldn_mitm` is for retail games that only know Nintendo's console-to-console service (`ldn:u`). With it, homebrew could no longer race PC and Android, players would need another sysmodule and `lan-play`, and every packet would take longer.

**Three ways to connect:**

1. **LAN** (the same Wi-Fi or phone hotspot): the game hosts (`vs_host.c`), and the others find it with `DISCOVER` / `OFFER` broadcasts to the subnet.
2. **Online (`HOST ONLINE`):** the game hosts, UPnP opens the port (`nat.c`), and the others type a 15-digit room code (`ip * 65536 + port`). The port is asked for 2 hours at a time; a router that only takes lasting openings gets one, and it is closed again when the game is left. Leaving does not wait for the router: a thread of its own closes the port, and the next game's port is only opened after that.
3. **A relay (`tools/vs_server.py`):** works behind an ISP's CGNAT and on mobile hotspots, with no port to open for the players. `PING` / `PONG` times keep the frame clocks in step.

Since `v1.3.4` hosting online also works without an open port (§7).

## 2. What must be the same on every machine

A Switch (ARM64) and a PC (x86_64 or ARM64) only stay in step if these three match. Check them before you port anything:

| What | Value | Where |
|---|---|---|
| Floating-point type | `-DRC_FPT=double` | `build.py`, `platform/switch/Makefile` |
| Fused multiply-add | `-ffp-contract=off` (AArch64's `FMADD` rounds differently from x86) | `build.py`, `platform/switch/Makefile` |
| Protocol number | the same `#define VS_BUILD`, or you get `VERSION MISMATCH` | `src/app.c` |

## 3. Fixes to port

Patches 1 to 5 are for faults in Horizon OS's `bsd:u` / `nifm` and a gap in `vs_server.py`. Patch 6 is needed as soon as a fast and a slow machine race. Patch 7 is a firewall note and a test driver.

### Patch 1: larger socket buffers and a network line in the log (`platform/switch/main_switch.c`)

**Problem:** `socketInitializeDefault()` asks for small buffers (`udp_tx = 9 KB`, `udp_rx = 41 KB`, `num_bsd_sessions = 3`). A race of 4 at 60 Hz sends about 156 KB/s, and `vs_host`, `net` and `nat` run at the same time, so packets can get lost.

**Fix:** give your own `SocketInitConfig`:

```c
#ifdef __SWITCH__
  Result nifm_rc = nifmInitialize(NifmServiceType_User);
  int nifm_ok = R_SUCCEEDED(nifm_rc);
  SocketInitConfig sock_cfg = *socketGetDefaultInitConfig();
  sock_cfg.udp_tx_buf_size  = 0x10000; /* 64 KB */
  sock_cfg.udp_rx_buf_size  = 0x20000; /* 128 KB */
  sock_cfg.sb_efficiency    = 4;
  sock_cfg.num_bsd_sessions = 4;
  sock_cfg.bsd_service_type = BsdServiceType_User;
  Result sock_rc = socketInitialize(&sock_cfg);
  int sock_ok = R_SUCCEEDED(sock_rc);
#endif
```

Once `stderr` goes to `save/log.txt`, write the address and the connection there. It helps when somebody cannot connect:

```c
#ifdef __SWITCH__
  if (nifm_ok) {
    u32 nip = 0, nmask = 0, ngw = 0, ndns1 = 0, ndns2 = 0;
    NifmInternetConnectionType ctype = 0;
    u32 wifi_bars = 0;
    NifmInternetConnectionStatus cstatus = 0;
    Result ic_rc = nifmGetInternetConnectionStatus(&ctype, &wifi_bars, &cstatus);
    Result ip_rc = nifmGetCurrentIpConfigInfo(&nip, &nmask, &ngw, &ndns1, &ndns2);
    if (R_SUCCEEDED(ip_rc)) {
      const unsigned char *a = (const unsigned char *)&nip;
      const unsigned char *m = (const unsigned char *)&nmask;
      const unsigned char *g = (const unsigned char *)&ngw;
      fprintf(stderr, "net: Switch IP %u.%u.%u.%u mask %u.%u.%u.%u gw %u.%u.%u.%u (conn=%d type=%d bars=%u rc=0x%x)\n",
              a[0], a[1], a[2], a[3], m[0], m[1], m[2], m[3], g[0], g[1], g[2], g[3],
              (int)cstatus, (int)ctype, (unsigned)wifi_bars, (unsigned)ic_rc);
    }
  }
#endif
```

### Patch 2: a sleep that sleeps, and the real gateway (`src/nat.c`)

**Problems:**

1. `src/nat.c` waits with `select(0, NULL, NULL, NULL, &tv)`, in `ssdp()` and in the loop that renews the UPnP lease every 50 minutes. On Horizon OS `select()` with `nfds == 0` returns `EINVAL` at once. The search for the router then waits 0 ms and finds nothing, and the renewal loop takes 100% of a CPU core.
2. `local_ip()` asks through `8.8.8.8:53`. That fails without internet and with a strict DNS MITM.
3. `ssdp()` guesses that the gateway ends in `.1` or `.254`.

**Fixes:**

1. Include `<switch.h>` under `#ifdef __SWITCH__` and add a sleep that works everywhere:
   ```c
   static void nat_sleep_ms(int ms) {
   #ifdef _WIN32
     Sleep((DWORD)ms);
   #elif defined(__SWITCH__)
     svcSleepThread((s64)ms * 1000000LL);
   #else
     usleep((useconds_t)ms * 1000u);
   #endif
   }
   ```
   Use `nat_sleep_ms(100)` in `ssdp()` and `nat_sleep_ms(1000)` in `worker()`'s renewal loop.
2. In `local_ip(char out[16])`, ask `nifmGetCurrentIpConfigInfo()` first on `__SWITCH__`:
   ```c
   #ifdef __SWITCH__
     {
       u32 nip = 0, nmask = 0, ngw = 0, ndns1 = 0, ndns2 = 0;
       if (R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&nip, &nmask, &ngw, &ndns1, &ndns2)) && nip != 0) {
         struct in_addr ia;
         ia.s_addr = nip;
         if (inet_ntop(AF_INET, &ia, out, 16) != NULL) return 0;
       }
     }
   #endif
   ```
3. In `ssdp()`, make room for a third gateway (`struct sockaddr_in gw[3]`) and add `ngw` from `nifmGetCurrentIpConfigInfo()` if it is neither `.1` nor `.254`. UPnP then works on any router or hotspot.

### Patch 3: finding LAN games, and more kinds of address (`src/net.c`)

**Problems:**

1. `net_scan()` sends `DISCOVER` to `INADDR_BROADCAST` (`255.255.255.255`) only. Horizon OS often drops that (`ENETUNREACH`), and a Linux machine with several network cards, Docker or a VPN sends it out on the default route only. It also calls `recvfrom()` without a `bind()` before.
2. `net_open()` and `net_room_parse()` only take a plain IPv4 address or 15 digits without dashes. A port (`:port`), a pasted `5-5-5` code or a host name such as `vs.example.com:27015` fails.

**Fixes:**

1. Include `<switch.h>` under `#ifdef __SWITCH__` (it declares `randomGet()`, so remove any `extern void randomGet(...)` of your own), and `<ifaddrs.h>` and `<net/if.h>` on Linux and macOS.
2. In `net_scan()`, `bind()` `S.fd` to `INADDR_ANY:0`. Work out the subnet's broadcast address: on Switch `(nip & nmask) | ~nmask` from `nifmGetCurrentIpConfigInfo()`, on Linux and macOS one for each IPv4 interface that is `IFF_UP | IFF_BROADCAST` (`getifaddrs()`). Send `DISCOVER` to those as well as to `INADDR_BROADCAST` and `INADDR_LOOPBACK`:
   ```c
   uint32_t subnet_bcast = 0;
   #ifdef __SWITCH__
     {
       u32 nip = 0, nmask = 0, ngw = 0, ndns1 = 0, ndns2 = 0;
       if (R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&nip, &nmask, &ngw, &ndns1, &ndns2)) && nip != 0 && nmask != 0)
         subnet_bcast = (nip & nmask) | ~nmask;
     }
   #endif
   for (int p = 0; p < NET_PORT_TRIES; ++p) {
     to.sin_port = htons((uint16_t)(NET_PORT + p));
     if (subnet_bcast) {
       to.sin_addr.s_addr = subnet_bcast;
       sendto(S.fd, (const char *)d, sizeof d, 0, (struct sockaddr *)&to, sizeof to);
     }
     to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
     sendto(S.fd, (const char *)d, sizeof d, 0, (struct sockaddr *)&to, sizeof to);
     to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
     sendto(S.fd, (const char *)d, sizeof d, 0, (struct sockaddr *)&to, sizeof to);
   }
   ```
3. In `net_open()`, try `getaddrinfo(host, NULL, &hint, &res)` (`AF_INET`, `SOCK_DGRAM`) when `inet_pton()` returns `!= 1`.
4. Let `net_room_parse(const char *text, char ip[16], int *port)` take, with the same signature:
   - a room code of 10 to 15 digits, with or without dashes and spaces (`12345-67890-12345`, `123456789012345`)
   - an IPv4 address (`192.168.1.50` with the default `NET_PORT`, or `192.168.1.50:27099`)
   - a host name (`vs.example.com`, `vs.example.com:27099`), looked up with `net_sock_init()` and `getaddrinfo()`

### Patch 4: the Switch as its own guest (`src/vs_host.c`)

**Problem:** the host's own player (`H.owner`) is only accepted from `127.0.0.1` (`loopback_addr(from)`). On some networks Horizon OS stamps such a packet with the Switch's Wi-Fi address instead.

**Fix:** in `vs_host_open()`, under `#ifdef __SWITCH__`, keep the address from `nifmGetCurrentIpConfigInfo()` in `uint32_t self_ip`. `loopback_addr()` accepts `127.0.0.0/8` or `H.self_ip`, and still no other machine.

### Patch 5: clocks and timeouts in the relay (`tools/vs_server.py`)

**Problem:** the original server knows message types `1..6` and ignores `PING (10)`. `net_clock_ahead_frames()` in `src/net.c` needs `rtt >= 0`, so through that server the frame clocks are never brought in step and the HUD shows no ping.

**Fixes:**

1. Answer `PING = 10` with `MAGIC + bytes([PONG]) + body` (`PONG = 11`) when `8 <= len(body)` and `len(data) <= 64`.
2. Add `TIMEOUT_RACED = 5.0`, as in `vs_host.c`, once `sender.raced = True`. A racer who vanishes is then gone after 5 s; before, the car rolled on for 20 s.
3. Add `TAKEOVER_AFTER = 3.0` against somebody taking over a player's place, check the packet size (`RACE_PACKET_MAX = 5 + 0x278 + 3`) and that the sender is in the race before passing a packet on, and use `time.monotonic()` instead of `time.time()`.

### Patch 6: a fast PC and a slow Switch (`src/net.h`, `src/net.c`, `src/app.c`)

**Problem:** a fast PC loads a course in about 4 frames (`0.06 s`), sends `HELLO(MENU_VS_LOADED)` and shows `"Please wait"`. A Switch needs about 600 frames (10 s) from its SD card. In the very frame it was done, the Switch set `loaded = 1`, saw that the PC was ready and went on to `MENU_VS_RACE` (`status = 1`), without ever sending its own `HELLO(MENU_VS_LOADED)`. The PC got `RACE` packets 60 times a second and still waited, until `VS_WAIT_MAX` sent both back to the lobby after 30 seconds.

**Fix, on both sides:**

1. **Sender (`src/app.c`):** count in `G.vs_loaded_sent` (in `vs_menu()`, after `net_poll()` has sent `MENU_VS_LOADED`), and only go to `MENU_VS_RACE` with `G.vs_loaded_sent >= 1`.
2. **Receiver (`src/net.h`, `src/net.c`, `src/app.c`):** add `int net_race_heard(int pcb)`, which returns `N.race != 0 && N.rx_any[pcb]`. `vs_others_loaded()` takes `pcb k` as loaded if `l->player[i].status == MENU_VS_LOADED` or `net_race_heard(k)`. Should the one `MENU_VS_LOADED` packet get lost on Wi-Fi, the first `RACE` packet 16 ms later starts the race.

### Patch 7: a firewall note and an AI driver for tests

- **Linux with a firewall (`ufw`, `nftables`):** when a Switch hosts and Linux looks for `GAMES NEARBY`, the Switch answers from port `27015:27024` to the port Linux searched from. `conntrack` does not see that as the answer to a broadcast, so the firewall drops the `OFFER`. Allow it:
  ```bash
  sudo ufw allow 27015:27024/udp
  sudo ufw allow in proto udp from 192.168.0.0/16 port 27015:27024
  ```
  Or type the Switch's address in `ONLINE VERSUS`: that `HELLO` goes straight to it, and `conntrack` lets the answer in.
- **Linux as the host:** the same rule is needed for the Switch to find and join the game; typing the address does not help there, as the firewall drops the Switch's `HELLO` too.
- **AI driver (`VS_AI`, `MT3DX_VS_AI=1..5`):** lets two machines race without anybody at the wheel, to test the network. The `MENU_VS` lobby has a `DRIVER: HUMAN / AI (EASY..ACE)` row (`m->vs.ai_driver`). During `G.vs_race`, `race_frame()` then drives `G.car` with `ai_step()` (automatic gears, the road, the traffic and the others' `rival_body`) and logs a `vs_ai` line with speed, RTT and steering every 5 s.

## 4. Typing an address

This lets players use host names (`vs.example.com:27015`) and paste room codes, instead of the arcade's number pad:

1. **Room for it:** make `menu_state.vs.ip` in `src/menu.h` a `char ip[64]` (it was `char ip[16]`), let `vs_ip_load()` in `src/app.c` accept `[0-9a-zA-Z.\-:]`, and make the buffer in `draw_vs()` (`src/menu.c`) a `char ip[72]`.
2. **Switch and Android:** the frontend calls `app_vs_kbd_row(1)`, asks `app_vs_kbd_req()` on the main thread, shows the system's keyboard (libnx `swkbd` on Switch) and hands the text back with `app_vs_set_addr()`. A tap on the join screen's field, or `VIEW`, asks for it.
3. **PC:** since `v1.3.4` this is upstream's own field (`menu_vs_type()` / `menu_vs_ctrl()` in `src/menu.c`: typing, selecting, Ctrl+A / C / X / V, right click). Fura's earlier `SDL_TEXTINPUT` code and `VS_ADDRBOX` button are gone.

## 5. Testing a port

### 5.1 The relay (`tools/vs_server.py`)

This checks that `PING` is answered. Try by hand what it does not cover: `HELLO` / `LOBBY` with 2 players, `TAKEOVER_AFTER`, `START` / `GO` / `RACE`, and `TIMEOUT_RACED` after 5 seconds.

```bash
python3 -c '
import socket, struct, subprocess, sys, time
srv = subprocess.Popen([sys.executable, "tools/vs_server.py", "27099"])
time.sleep(0.4)
try:
    M = b"WV\x01"
    s1 = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s1.settimeout(1.0)
    s1.sendto(M + bytes([10]) + struct.pack("<II", 0x11111111, 123456), ("127.0.0.1", 27099))
    r, _ = s1.recvfrom(256)
    assert r[:4] == M + bytes([11]) and struct.unpack_from("<II", r, 4) == (0x11111111, 123456)
    print("PASS: PING -> PONG RTT echo works")
finally:
    srv.terminate(); srv.wait(timeout=3)
'
```

### 5.2 Two games on one Linux machine

```bash
cp -r output/save /tmp/vs_h1 && cp -r output/save /tmp/vs_c2
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=36 MT3DX_VSAUTO=host:2 MT3DX_NETLOG=1 MT3DX_NET_LAG=35,10,1,0 MT3DX_AUTOQUIT=32 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/vs_h1 --size 320x180 &
sleep 1
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=36 MT3DX_VSAUTO=join MT3DX_NETLOG=1 MT3DX_NET_LAG=35,10,1,0 MT3DX_AUTOQUIT=32 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/vs_c2 --size 320x180 &
wait
```

### 5.3 Switch and PC

1. **The log (`sdmc:/switch/<app>/save/log.txt`):** has a line `net: Switch IP ... mask ... gw ...` and no `socketInitialize` error.
2. **LAN, both ways:** the PC hosts and the Switch sees it in `GAMES NEARBY`; then the Switch hosts and the PC sees it. Finish a race.
3. **Relay (`tools/vs_server.py`):** both connect to `host:port` (on Switch with `X` and `swkbd`). The ping shows in **Network Options** and in the race, and the cars move smoothly.
4. **`HOST ONLINE` on the Switch:** the router is found in 1 to 2 s, no CPU core runs hot, and the 15-digit room code shows.

## 6. Files

| File | What it does |
|---|---|
| [`platform/switch/main_switch.c`](../../platform/switch/main_switch.c) | `SocketInitConfig`, the `nifm` line in the log, `swkbd` |
| [`src/nat.c`](../../src/nat.c) | `nat_sleep_ms()`, `local_ip()` with `nifm`, the real gateway in `ssdp()` |
| [`src/net.c`](../../src/net.c) | `DISCOVER` to the subnet, host names (`getaddrinfo`), `net_room_parse()` |
| [`src/vs_host.c`](../../src/vs_host.c) | `self_ip` |
| [`tools/vs_server.py`](../../tools/vs_server.py) | `PING` / `PONG`, `TIMEOUT_RACED`, `TAKEOVER_AFTER`, `time.monotonic()` |
| [`src/app.h`](../../src/app.h), [`src/app.c`](../../src/app.c), [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c), [`platform/sdl2/main_sdl.c`](../../platform/sdl2/main_sdl.c) | The 64-byte `vs.ip`, the `swkbd` hook, host names in the address field |

## 7. Hosting online without an open port

**Status:** made by upstream (Super3DX+ `v1.3.0`), here since `v1.3.4`. Not yet tested on real devices by this fork. It took the place of an earlier plan (message types `12..17` on `tools/vs_server.py`) that was never built.

With **ONLINE SERVICES** on (Network Options):

1. The host's game asks Cloudflare's STUN server which address its socket is seen at, and gives that to the chosen server under the room code.
2. A joiner gets the address from the server and leaves its own. Both send to each other, so both routers let the game through.
3. If that fails for 6 seconds, the joiner goes through a relay (Cloudflare's TURN), if the server's owner has it on (`server/RELAY.md`).

| File | What it does |
|---|---|
| [`src/stun.c`](../../src/stun.c) | STUN and TURN on the game's own socket |
| [`src/punch.c`](../../src/punch.c) | The calls to the server: register, join, take a joiner, relay credentials |
| [`src/http.c`](../../src/http.c) | HTTP: WinHTTP, libcurl (loaded at run time), Java on Android, static `switch-curl` on Switch |
| [`server/`](../../server), [`server-py/`](../../server-py) | The server (Cloudflare Workers, or Python for a local one) |

**Keep to this in a fork:** STUN, TURN and punch packets only go through the main socket `H.fd` (the second one is for ZeroTier, §8). `vs_host.c` looks for STUN replies only when `!via_zt`, and `traverse()` sends with `via_zt = 0`. ZeroTier players on `H.zt_fd` need no hole in a router.

**Limit:** when both sides are behind symmetric NAT, only the relay works.

## 8. Hosting over ZeroTier on Switch (`zerotier-nx`)

**Status:** works with an unmodified [`zerotier-nx`](https://github.com/UnderwaterOverground/zerotier-nx) sysmodule on Atmosphère. No ZeroTier code (BSL / GPL) is in Fura3DXPlus, which stays MIT.

### 8.1 Two problems and their fixes

1. **A socket on `0.0.0.0` never reached ZeroTier.**
   - `zerotier-nx` sits between the game and `bsd:u`. It does not bind an `INADDR_ANY` socket in its own network stack (`SetEagerDualUdp(false)`, so `ztnx_net_udp_bind` in `smoltcp` is never called). A host on `0.0.0.0:27015` therefore lost every packet from ZeroTier.
   - **Fix ([`src/vs_host.c`](../../src/vs_host.c)):** `vs_host_open()` asks `ztnx:ctl` for the Switch's ZeroTier address (`10.147.17.x`) and opens a second socket, `H.zt_fd`, on `<zt_ip>:<port>`. For that one `VSock::Bind()` sets `virtual_only = true` and calls `ztnx_net_udp_bind(port)` at once. `vs_host_poll()` reads both: `H.fd` for this machine (`127.0.0.1`) and the LAN, `H.zt_fd` for ZeroTier. Each `player` has a `via_zt` flag, so the answers (`OFFER`, `LOBBY`, `GO`, `RACE`, `PONG`, `CLOSED`) leave through the right socket. Players on the LAN and on ZeroTier can share one lobby.
2. **Broadcasts got lost.**
   - `zerotier-nx` only delivers packets sent to its own address (`deliver_udp`, `self.addrs.contains(&d.dst.ip())`). `255.255.255.255` and `10.147.17.255` are dropped.
   - **Fix ([`src/net.c`](../../src/net.c)):** `net_scan()` also sends `DISCOVER` to each ZeroTier peer that `ztnx:ctl` names (`GetPeers`, on Switch), and to each IPv4 address in `<save>/lan_peers.txt`, one a line, on any platform. The file is optional. On Switch `stat()` checks for it first, so the log does not fill with `ServiceFs` 202 lines.

### 8.2 Files

| File | What it does |
|---|---|
| [`src/ztnx_ipc.h`](../../src/ztnx_ipc.h), [`src/ztnx_ipc.c`](../../src/ztnx_ipc.c) | Talks to `"ztnx:ctl"`, in plain `libnx` and MIT. It asks Atmosphère first whether the service is there (`HasService`, TIPC cmd `65100`), so a Switch without `zerotier-nx` does not hang. Then `serviceDispatchImpl` cmd `0` (`GetStatus`) and cmd `4` (`GetPeers`), a short session each. Empty functions on other platforms |
| [`src/vs_host.c`](../../src/vs_host.c) | The two sockets `H.fd` (`INADDR_ANY`) and `H.zt_fd` (`<zt_ip>:<port>`), `via_zt` for each player and in the `DISCOVER` / `HELLO` checks |
| [`src/net.h`](../../src/net.h), [`src/net.c`](../../src/net.c) | `net_set_save_dir()`, `DISCOVER` to `ztnx_get_peers()` and `<save>/lan_peers.txt` |
| [`src/app.c`](../../src/app.c), [`src/menu.c`](../../src/menu.c), [`platform/switch/main_switch.c`](../../platform/switch/main_switch.c) | A `zerotier-nx` line in the log, `ZEROTIER: <ip>` in Network Options and on the `LAN VERSUS` host screen, and a ZeroTier room code in `ONLINE VERSUS` when UPnP fails (CGNAT, hotspot) |

### 8.3 How to use it

1. Run `zerotier-nx` on the Switch and ZeroTier on the PC or Android device, in the same ZeroTier network.
2. On the Switch choose `LAN VERSUS` > `HOST A GAME` (always port `27015`; it shows `ZEROTIER: 10.147.17.X : 27015`), or `ONLINE VERSUS` > `HOST ONLINE` (a ZeroTier room code if UPnP fails).
3. On the PC or Android device, either:
   - open `ONLINE VERSUS`, type `10.147.17.X` (for `LAN VERSUS`) or the room code / `10.147.17.X:<port>` (for `HOST ONLINE`), then `CONNECT`; or
   - put `10.147.17.X` on a line of its own in `output/save/lan_peers.txt` (PC) or `Android/data/com.furahan.fura3dxplus/files/wmmt/lan_peers.txt` (Android). `LAN VERSUS` then finds the Switch by itself.

## 9. When a player leaves before a junction (`yt::CBranch`)

**Status:** fixed. In the arcade and in Super3DX+, a race broke off when a player left or went silent just before or during a route choice, for example at Osaka Tonbori's first fork.

### 9.1 Cause

1. **The packets made up for a missing player were thrown away (`link_gone_step()`, `src/car.c`).**
   - `CLinx::ReqRecv()` (`0x89eefe8`) checks that `M32(pkt + 0) == SLxPacket::GetSum(pkt)`, the signed sum of bytes `[4..0x277]`, before it copies `rc_link_rx[pcb]` into `LX_PCB_ARRAY`.
   - `link_gone_step()` changed the packet (`LX_COUNT`, `LX_POS`, `LX_VEL`, the finished flag at `+0x74`) but not the sum at `+0x00`, so none was accepted.
2. **The vote waited for the missing player (`yt::CBranch::Exec()`, `0x8996568`).**
   - A `SLxPacket` carries the vote, `SLxPacketBranch` (`+0x3c`, 32 bytes: `float odo[4]`, `float side[4]`), and `branch_state` (`+0x60`: `1` waiting, `2` past the vote line, `3` decided).
   - Once the others are past the line (`BRANCH_STATE == 2`), `CBranch::Exec()` waits as long as any rival in `LX_PCB_ARRAY` has `e + 0x60 == 1`. If a rival leaves in state 2, it hangs in state 3.
   - `CAreaProcessorJunction::DecideBranch()` is then never called. 1.5 to 2.5 s later the car reaches the fork, and `CAreaProcessorJunction::MoveToNext()` goes into an area that is `NULL`. The log says `versus junction: state 0 (areas 0 0), 0.00 km to the goal`, and the game crashes or disconnects.
   - The timeout for a silent player (`TIMEOUT_RACED`, `VS_GONE_RACE`: 5.0 s) is longer than the 2 s or so between the line and the fork, so it came too late.

### 9.2 Fix

1. **A right sum and no vote (`src/car.c`):** `lx_packet_sum()` works as `SLxPacket::GetSum()`; `link_gone_step()` writes `W32(rp, lx_packet_sum(VA(rp)))`. For a player who is gone, `rp + 0x60` and `e + 0x60` (`LX_BRANCH_STATE`) are `0`, which is neither `1` nor `2`.
2. **A guard before the vote (`link_branch_guard()` in `src/car.c`):**
   - `car_update()` calls it just before `call(f_8983f64, 1, P.gin_ptr)`. Its addresses are relative (`RCA(...)`: `BRANCH_PROC`, `BRANCH_STATE`, `BRANCH_EARLY`, `LX_N_OTHERS`), so it works with the Japan and the Export game.
   - For a player who is gone it clears `CLxRival + 8` ("on the road"), so that `CBranch` notes `odo = 0`.
   - It counts how long each player's `LX_COUNT` has stood still (`peer_stall_frames[pcb]`) and how long `CBranch` has waited in state 2 or 3 (`branch_wait_frames`).
   - In state 2 it leaves out a player who is gone (`link_gone`) or silent (`branch_wait_frames >= 35 && peer_stall_frames[pcb] >= 25`, or `>= 75` frames in any case). That player's vote at `e + 0x3c` becomes the exact mean of the active ones. `Accumulate()` and `Divide(n_others + 1)` then give the same result on every machine as without that player. `e + 0x60` becomes `0`.
   - In state 3 a missing player still at `e + 0x60 == 2` is set to `0` too, so `CBranch` goes back to state 1 for the next junction.
3. **Leaving is noticed (`src/net.c`, `src/app.c`):** `net_close()` sends `BYE` 3 times, as `GO` and `CLOSED` are, so a lost packet does not delay `car_link_drop()`. When the host closes or goes quiet (`G.vs_closed`), `src/app.c` calls `car_link_drop()` for the rivals at once, and nobody hangs at a junction during the 3 seconds of the message.

### 9.3 Tested

Three games on one Linux machine, by script, on Osaka Tonbori (`ramp 14`, 5 km). One left just before the first junction, once killed (`SIGKILL`) and once properly (`SIGTERM`, `BYE`). Both times the other two came to the same route (`state 2 → 3 → 1`), passed the fork with `4.60 km` to go and raced on.
