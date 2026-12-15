# Cross-Platform Online & LAN Versus — Fork Porting Guide

This guide documents how **Fura3DXPlus** enables native cross-platform **LAN** and **Online Versus** between **Nintendo Switch (Horizon OS)** and **PC / Linux / Windows / macOS / Android**, and how to transplant these changes cleanly into any other **Super3DX+** fork (upstream Super3DX+, Super3DXPlus-NX, Re3DX+, or future handheld/console ports).

> **Wire Compatibility:** Every change below stays **100% wire-compatible** with the upstream `WV\x01` UDP protocol and existing `VS_BUILD` (no protocol bump required).

---

## 1. Architecture Overview (and Why Not `ldn_mitm`)

Super3DX+ forks already share a platform-agnostic little-endian UDP stack (`src/net.c`, `src/vs_host.c`, `tools/vs_server.py`) carrying the arcade cabinet's `SLxPacket` (`0x278` bytes) from the recompiled x86 memory image.

- **Use standard Horizon OS BSD sockets (`bsd:u` + `nifm`), NOT `ldn` / `ldn_mitm`:**
  - Horizon OS provides a full FreeBSD-derived BSD UDP/TCP socket stack to Switch homebrew.
  - Direct UDP packets to a PC, router, or relay server **never touch Nintendo's servers** — crossplay works even on Atmosphere CFW with **DNS MITM / Exosphere / Incognito** enabled.
  - `ldn_mitm` is an Atmosphere sysmodule designed only to tunnel Nintendo's proprietary Switch-only ad-hoc service (`ldn:u`) for retail games that lack UDP sockets. Routing homebrew through `ldn` / `ldn_mitm` breaks native PC/Android crossplay, requires users to install an extra sysmodule + `lan-play`, and adds encapsulation latency.
- **Three Supported Crossplay Topologies:**
  1. **LAN (Same Wi-Fi or Phone Hotspot):** In-app host (`vs_host.c`) + subnet-directed UDP `DISCOVER`/`OFFER` auto-discovery.
  2. **Direct Online (`HOST ONLINE`):** In-app host (`vs_host.c`) + UPnP port forwarding (`nat.c`) + 15-digit room code (`ip * 65536 + port`).
  3. **Dedicated Relay (`tools/vs_server.py`):** Works behind ISP **CGNAT** and mobile hotspots for both Switch and PC with zero router port forwarding, using `PING`/`PONG` RTT measurement for frame-clock sync.

---

## 2. Critical Cross-Platform Sync Invariants

Before porting the networking patches, verify that **every target platform** in your fork matches these three invariants so Switch (ARM64) and PC (x86_64/ARM64) stay deterministic and never hit `VERSION MISMATCH`:

| Invariant | Required Value | Where to Check |
|---|---|---|
| Floating-point type | `-DRC_FPT=double` | `build.py` & `platform/switch/Makefile` |
| FMA contraction | `-ffp-contract=off` (prevents AArch64 `FMADD` drift vs x86) | `build.py` & `platform/switch/Makefile` |
| Versus protocol build | Identical `#define VS_BUILD` across all builds racing together | `src/app.c` (`VS_BUILD`) |

---

## 3. Core Fixes to Port (Required for Reliable Horizon OS & Relay Play)

The 5 patches below fix real Horizon OS `bsd:u` / `nifm` bugs and a `vs_server.py` protocol omission present in stock Super3DX+ forks.

### Patch 1 — Horizon OS BSD Socket Buffers & `nifm` Diagnostics (`platform/switch/main_switch.c`)

**Problem:** `socketInitializeDefault()` only allocates small UDP buffers (`udp_tx = 9 KB`, `udp_rx = 41 KB`, `num_bsd_sessions = 3`), which can drop packets under 4-player 60 Hz race load (`~156 KB/s`) or concurrent `vs_host` + `net` + `nat` threads.

**Fix:** Replace `socketInitializeDefault()` with an explicit `SocketInitConfig` and log `nifmGetCurrentIpConfigInfo()` at startup for troubleshooting:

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

After redirecting `stderr` to `save/log.txt`, log the active IP/mask/gateway/connection state:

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

---

### Patch 2 — Fix Horizon OS `select(0)` Busy-Spin & Use `nifm` IP/Gateway (`src/nat.c`)

**Problems:**
1. Stock `src/nat.c` uses `select(0, NULL, NULL, NULL, &tv)` to sleep in `ssdp()` and the 50-minute UPnP lease-renewal loop. On Horizon OS `bsd:u`, `select()` with `nfds == 0` returns `EINVAL` immediately — breaking SSDP router discovery (0 ms wait) and turning the lease-renewal thread into a **100% CPU busy-spin**.
2. `local_ip()` probes `8.8.8.8:53`, which fails on offline/LAN-only Switches or strict DNS MITM setups.
3. `ssdp()` only guesses `.1` and `.254` for the gateway instead of querying Horizon OS's real gateway.

**Fixes in `src/nat.c`:**
1. Include `<switch.h>` under `#ifdef __SWITCH__` and add a cross-platform sleep helper:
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
   Use `nat_sleep_ms(100)` inside `ssdp()` and `nat_sleep_ms(1000)` inside `worker()`'s lease-renewal loop.
2. In `local_ip(char out[16])`, query `nifmGetCurrentIpConfigInfo()` first on `__SWITCH__`:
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
3. In `ssdp()`, expand `struct sockaddr_in gw[3]` and append `ngw` from `nifmGetCurrentIpConfigInfo()` if distinct from `.1` and `.254`, so UPnP works on any home router or phone hotspot subnet.

---

### Patch 3 — Subnet-Directed LAN Broadcast (Switch + Linux) + DNS / `host:port` / Dashed Codes (`src/net.c`)

**Problems:**
1. `net_scan()` only broadcasts `DISCOVER` to `INADDR_BROADCAST` (`255.255.255.255`), which Horizon OS `bsd:u` frequently drops/rejects (`ENETUNREACH`) and which on multi-NIC / Docker / VPN Linux hosts leaves only the default route. Also `net_scan()` didn't explicitly `bind()` its UDP socket before calling `recvfrom()`.
2. `net_open()` and `net_room_parse()` only accept literal dotted IPv4 or undashed 15-digit codes (no `:port`, no dashed `5-5-5` paste, and no DNS hostnames like `vs.example.com:27015`).

**Fixes in `src/net.c`:**
1. Include `<switch.h>` under `#ifdef __SWITCH__` (also provides `randomGet()` directly, so remove any duplicate `extern void randomGet(...)` prototype), and `<ifaddrs.h>` + `<net/if.h>` on non-Windows POSIX (Linux/macOS).
2. In `net_scan()`, explicitly `bind()` `S.fd` to `INADDR_ANY:0`, collect subnet-directed broadcast addresses on Switch (`(nip & nmask) | ~nmask` via `nifmGetCurrentIpConfigInfo()`) **and** on Linux/macOS (`getifaddrs()` → every `IFF_UP | IFF_BROADCAST` IPv4 interface), and send `DISCOVER` to all subnet broadcasts **in addition to** `INADDR_BROADCAST` and `INADDR_LOOPBACK`:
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
3. In `net_open()`, fall back to `getaddrinfo(host, NULL, &hint, &res)` (`AF_INET`, `SOCK_DGRAM`) if `inet_pton()` returns `!= 1`.
4. In `net_room_parse(const char *text, char ip[16], int *port)`, support all four formats without changing the function signature:
   - 10–15 digit room code with optional dashes/spaces (`12345-67890-12345` or `123456789012345`)
   - Dotted IPv4 (`192.168.1.50` → default `NET_PORT`, or `192.168.1.50:27099`)
   - DNS hostname (`vs.example.com` or `vs.example.com:27099`) resolved to dotted IPv4 via `net_sock_init()` + `getaddrinfo()`

Reference implementation: [`src/net.c`](../../src/net.c).

---

### Patch 4 — Switch Loopback Guard for In-App Host (`src/vs_host.c`)

**Problem:** `vs_host.c` only accepts the host's own player ID (`H.owner`) from `127.0.0.1` (`loopback_addr(from)`). On some Horizon OS network states, local UDP traffic sent to `INADDR_ANY` can arrive stamped with the Switch's own Wi-Fi IP instead of `127.0.0.1`.

**Fix:** Store `uint32_t self_ip` from `nifmGetCurrentIpConfigInfo()` in `vs_host_open()` under `#ifdef __SWITCH__`, and allow `loopback_addr()` to match either `127.0.0.0/8` or `H.self_ip` (still rejecting any remote machine).

Reference implementation: [`src/vs_host.c`](../../src/vs_host.c).

---

### Patch 5 — Fix `PING`/`PONG` Clock Sync & Race Timeouts in `tools/vs_server.py`

**Critical Bug in Stock `vs_server.py`:** Stock `tools/vs_server.py` only handles message types `1..6` and ignores `PING (10)`. Because `src/net.c`'s `net_clock_ahead_frames()` requires `rtt >= 0`, **frame-clock sync and HUD ping are completely disabled when playing through stock `vs_server.py`**!

**Fixes in `tools/vs_server.py`:**
1. Handle `PING = 10` → echo `MAGIC + bytes([PONG]) + body` (`PONG = 11`) whenever `8 <= len(body)` and `len(data) <= 64`.
2. Add `TIMEOUT_RACED = 5.0` (matching `vs_host.c`) once `sender.raced = True` so a disconnected racer drops cleanly in 5 s instead of ghost-coasting for 20 s.
3. Add `TAKEOVER_AFTER = 3.0` anti-hijack protection, `RACE_PACKET_MAX = 5 + 0x278 + 3` packet size validation, race-membership check before relaying, and switch from `time.time()` to `time.monotonic()`.

Reference implementation: [`tools/vs_server.py`](../../tools/vs_server.py).

---

### Patch 6 — Fix Fast-PC vs. Slow-Switch Race-Loading Deadlock (`src/net.h`, `src/net.c`, `src/app.c`)

**Problem (Critical for Switch ↔ PC Crossplay):** A fast PC loads a course in ~4 frames (`0.06 s`), sends `HELLO(MENU_VS_LOADED)`, and waits on `"Please wait"`. A Nintendo Switch loading from SD card takes ~600 frames (`~10 s`). In stock `src/app.c`, on the exact frame the Switch finishes loading, it set `loaded = 1`, saw that the PC was already loaded, and **in the same frame** transitioned to `MENU_VS_RACE` (`status = 1`) — *never transmitting even a single `HELLO(MENU_VS_LOADED)` packet*. The PC then received 60 Hz `RACE` packets from the Switch for 30 seconds while still stuck on `"Please wait"`, until `VS_WAIT_MAX` kicked both back to the lobby!

**Fix (Both Sender & Receiver):**
1. **Sender (`src/app.c`):** Track `G.vs_loaded_sent` (incremented inside `vs_menu()` after `net_poll()` sends `MENU_VS_LOADED`), and require `G.vs_loaded_sent >= 1` before transitioning to `MENU_VS_RACE`.
2. **Receiver (`src/net.h`, `src/net.c`, `src/app.c`):** Expose `int net_race_heard(int pcb)` returning `N.race != 0 && N.rx_any[pcb]`. In `vs_others_loaded()`, mark `pcb k` loaded if **either** `l->player[i].status == MENU_VS_LOADED` **or** `net_race_heard(k)` — so even if the single `MENU_VS_LOADED` UDP packet is dropped on Wi-Fi, the very first `RACE` packet (16 ms later) immediately unblocks the start!

---

### Patch 7 — Linux Firewall Note & Versus AI Benchmark Driver

- **Linux `ufw` Firewall & Broadcast Replies:** When Switch hosts LAN and Linux scans `GAMES NEARBY`, Switch replies unicast from source port `27015:27024` to Linux's ephemeral scanner port. Linux `conntrack` does not associate a unicast reply with a broadcast query, so stateful firewalls (`ufw` / `nftables`) drop the `OFFER` unless you allow LAN host replies:
  ```bash
  sudo ufw allow 27015:27024/udp
  sudo ufw allow in proto udp from 192.168.0.0/16 port 27015:27024
  ```
  *(Alternatively, entering Switch's LAN IP directly in `ONLINE VERSUS` sends a unicast `HELLO` which `conntrack` tracks automatically.)*
- **AI Driver in LAN/Online Versus (`VS_AI` / `MT3DX_VS_AI=1..5`):** For hands-free cross-platform netcode benchmarking (Switch AI vs. PC AI), `MENU_VS` lobby includes a `DRIVER: HUMAN / AI (EASY..ACE)` toggle (`m->vs.ai_driver`, plus `MT3DX_VS_AI=1..5` env var). When active during `G.vs_race`, `race_frame()` drives `G.car` with `ai_step()` (using AT shifts, road/traffic observations, and remote `rival_body` positions) and logs `vs_ai` speed/RTT/steering telemetry every 5 s.

---

## 4. Optional UX Enhancements (Hostnames, Switch `swkbd`, Desktop Typing / Paste)

To let Switch and PC players enter domain names (`vs.example.com:27015`) or paste room codes cleanly without touching the numeric arcade keypad:

1. **Expand `menu_state.vs.ip`** from `char ip[16]` to `char ip[64]` in `src/menu.h`, update `vs_ip_load()` in `src/app.c` to allow `[0-9a-zA-Z.\-:]`, and expand the temporary display buffer in `draw_vs()` (`src/menu.c`) to `char ip[72]`.
2. **Add platform capability hooks in `src/app.h` / `src/app.c`:**
   ```c
   void app_vs_kbd_row(int on);                 /* Switch/handheld calls with 1 */
   int  app_vs_kbd_req(char *initial, int cap); /* Polled on main thread -> opens OSK */
   void app_vs_set_addr(const char *addr);      /* Writes sanitized text back */
   int  app_vs_typing(void);                    /* 1 when MENU_VS ONLINE is idle */
   void app_vs_type_char(int ch);               /* Direct keyboard char / backspace */
   ```
3. **Add `VS_ADDRBOX` button in `src/menu.c`** over `{ VS_LEFT, 182, 410, 56 }` (visible when `MENU_VS_NET && MENU_VS_OFF`):
   - Tapping the box or pressing `VIEW` (`X` on Switch) sets `m->vs_kbd_req = 1` when `m->vs_kbd_row` is enabled.
   - Shorten the header to `"ADDRESS / ROOM CODE"` (`2.2f`) when `m->vs_kbd_row && off` so the right-aligned `"[X] KEYBOARD"` (`2.0f`) badge has plenty of breathing room without overlapping.
4. **Switch frontend (`platform/switch/main_switch.c`):** Call `app_vs_kbd_row(1)` after `app_init()`, poll `app_vs_kbd_req()` in the main loop, pause audio/rumble, run libnx `swkbdCreate` / `swkbdShow` (`SwkbdType_QWERTY`), drain stale SDL events, call `app_vs_set_addr()`, and reset frame `last = now_s()`.
5. **Desktop frontend (`platform/sdl2/main_sdl.c`):** On `SDL_TEXTINPUT` (when `app_vs_typing()` is true), forward valid characters through the thread-safe event queue (`app_vs_type_char()`); on `Ctrl+V` / `Cmd+V`, read `SDL_GetClipboardText()` and pass to `app_vs_set_addr()`.

---

## 5. Verification Checklist After Porting

### 5.1 Relay Server Protocol Test (`tools/vs_server.py`)
Verify `PING`/`PONG`, 2-player `HELLO`/`LOBBY`, `TAKEOVER_AFTER`, `START`/`GO`/`RACE` relay, and 5-second `TIMEOUT_RACED`:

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

### 5.2 Two-Instance Headless LAN Cross-Check (Linux)
```bash
cp -r output/save /tmp/vs_h1 && cp -r output/save /tmp/vs_c2
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=36 MT3DX_VSAUTO=host:2 MT3DX_NETLOG=1 MT3DX_NET_LAG=35,10,1,0 MT3DX_AUTOQUIT=32 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/vs_h1 --size 320x180 &
sleep 1
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=36 MT3DX_VSAUTO=join MT3DX_NETLOG=1 MT3DX_NET_LAG=35,10,1,0 MT3DX_AUTOQUIT=32 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/vs_c2 --size 320x180 &
wait
```

### 5.3 Real Hardware Switch ↔ PC Checklist
1. **Startup log (`sdmc:/switch/<app>/save/log.txt`):** Confirm `net: Switch IP ... mask ... gw ...` prints cleanly with no `socketInitialize` errors.
2. **LAN Auto-Discovery (both directions):** PC hosts LAN → Switch sees it in `GAMES NEARBY`; Switch hosts LAN → PC sees it in `GAMES NEARBY`; race completes smoothly.
3. **Relay Crossplay (`tools/vs_server.py`):** Switch (via `X` → `swkbd`) + PC both connect to `host:port`; verify live ping in **Network Options** & race HUD and smooth 60 Hz sync.
4. **UPnP Direct Online (`HOST ONLINE` on Switch):** Confirm SSDP completes in 1–2 s with no CPU spike and displays the 15-digit room code.

---

## 6. Reference Files in Fura3DXPlus

| File | Role |
|---|---|
| [`platform/switch/main_switch.c`](../../platform/switch/main_switch.c) | Custom `SocketInitConfig`, `nifm` startup diagnostics, `swkbd` applet |
| [`src/nat.c`](../../src/nat.c) | `nat_sleep_ms()`, `nifm` `local_ip()`, real gateway in `ssdp()` |
| [`src/net.c`](../../src/net.c) | Switch subnet-directed `DISCOVER`, DNS `getaddrinfo`, extended `net_room_parse()` |
| [`src/vs_host.c`](../../src/vs_host.c) | Switch `self_ip` loopback guard |
| [`tools/vs_server.py`](../../tools/vs_server.py) | `PING`/`PONG` echo, `TIMEOUT_RACED`, `TAKEOVER_AFTER`, `time.monotonic()` |
| [`src/app.h`](../../src/app.h), [`src/app.c`](../../src/app.c), [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c), [`platform/sdl2/main_sdl.c`](../../platform/sdl2/main_sdl.c) | 64-byte `vs.ip`, `VS_ADDRBOX`, Switch `swkbd` hook, desktop typing & `Ctrl+V` paste |


---

## 7. Zero-Port-Forwarding P2P NAT Traversal (NAT-PMP, UDP Hole Punching & Automatic Relay Fallback)

> **Status: Theoretical / Planned (Not Yet Implemented)** — Researched and architecturally verified for future implementation in Fura3DXPlus or other Super3DX+ forks. Sections 1–6 above are **Implemented & Verified**.

### 7.1 Why `ldn` / `ldn_mitm` Does Not Solve Serverless Internet P2P

- **Native Switch `ldn`** is short-range local Wi-Fi Direct (~10 m in the same room) with zero Internet routing.
- **`ldn_mitm` / `switch-lan-play` / RyuLDN** only work over the Internet because they connect to a **central relay/room server** that forwards tunneled frames between consoles — they are not serverless P2P, and they break native Switch ↔ PC/Android crossplay.
- True zero-port-forwarding P2P over standard BSD UDP sockets (`bsd:u`) works across **every** platform (Switch, Linux, Windows, macOS, Android) using standard NAT-traversal techniques below.

### 7.2 NAT Traversal Comparison Matrix

| Strategy | Manual Port Forward? | External Server? | Works Behind CGNAT / Mobile Hotspot? | Typical Success Rate | Race Latency |
|---|---|---|---|---|---|
| **UPnP + NAT-PMP** *(UPnP already in `src/nat.c`; NAT-PMP planned)* | **No** | **None** | **No** (fails on CGNAT or disabled router mapping) | ~45–55% | Direct P2P (lowest) |
| **Zero-Server STUN UDP Hole Punch** *(peers swap STUN codes out-of-band)* | **No** | **None** (public STUN only) | **Cone CGNAT: Yes** / Symmetric: No | ~65–75% | Direct P2P (lowest) |
| **Rendezvous + UDP Hole Punch (ICE-Lite)** | **No** | Tiny stateless UDP introducer (0 race bandwidth) | **Cone CGNAT: Yes** / Symmetric↔Symmetric: No | ~75–85% | Direct P2P (lowest) |
| **Rendezvous + Hole Punch + Automatic Relay Fallback** *(Steam / Discord / Tailscale model)* | **No** | One tiny UDP server (`vs_server.py` v2; relays only when punch fails) | **Yes — 100%** (even strict 4G/5G Symmetric CGNAT) | **~100%** | Direct P2P (~80%), Relay (~20%) |

> **Hard NAT Limit:** When **both** peers sit behind **Symmetric NAT** (common on 4G/5G cellular hotspots and strict carrier CGNAT), each outbound destination gets a different unpredictable external port. No direct P2P technique can traverse Symmetric↔Symmetric NAT without falling back to a relay server.

### 7.3 Planned Architecture

#### Phase A — Pure Zero-Server Improvements (`src/nat.c`)
1. **NAT-PMP (RFC 6886) alongside UPnP SSDP:** Send a 12-byte UDP mapping request (`ver=0, op=1 (UDP), internal_port, external_port, lifetime=7200`) and external-IP request (`ver=0, op=0`) to `<gateway>:5351` using the real gateway IP (`nifmGetCurrentIpConfigInfo()` on Switch). Enables automatic port opening in <300 ms on OpenWrt, pfSense, UniFi, AirPort, and routers where UPnP is disabled.
2. **Dual-STUN NAT-Type Probing:** Query two STUN servers from the same local UDP port to classify **Cone NAT** (same mapped external port → hole-punchable) vs. **Symmetric NAT** (different mapped external port → relay required) and show an explicit diagnostic line on `HOST ONLINE`.

#### Phase B — Multi-Room Rendezvous, Simultaneous UDP Hole Punch & Relay Fallback (`tools/vs_server.py`, `src/net.c`, `src/vs_host.c`)

Extends the `WV\x01` UDP protocol with message types `12..17` (keeping types `1..11` 100% untouched for direct LAN/IPv4 compatibility):

| Type | Name | Direction | Purpose |
|---|---|---|---|
| `12` | `ROOM_CREATE` | Host (`H.fd`) → Server | Registers host's live NAT-mapped `IPv4:port`; server creates a room |
| `13` | `ROOM_CREATED` | Server → Host | Returns a short 6-digit room code (e.g. `482-917`) |
| `14` | `ROOM_JOIN` | Client (`N.fd`) → Server | Submits 6-digit room code from client's live UDP socket |
| `15` | `PEER_INTRO` | Server → Host & Client | Introduces each peer's public `IPv4:port` + player ID |
| `16` | `PUNCH` | Peer ↔ Peer | Direct UDP hole-punch probe sent every 100 ms for up to 1.5 s |
| `17` | `PUNCH_ACK` | Peer ↔ Peer | Confirms direct P2P path open; switches traffic off the server |

**Connection Flow:**
1. Host opens `H.fd` (`vs_host.c`) and sends `ROOM_CREATE` to the rendezvous server → receives 6-digit room code (`482-917`).
2. Joining player (Switch or PC) enters `482917`; `net.c` uses an **unconnected** UDP socket (`sendto`/`recvfrom` instead of `connect()`, so `N.fd` can talk to both the rendezvous server and the direct host simultaneously) and sends `ROOM_JOIN`.
3. Server sends `PEER_INTRO` to both Host and Client. Both immediately blast `PUNCH` probes directly to each other's public `IPv4:port`.
4. **Direct P2P Win (~80% of networks, including Cone CGNAT):** Upon receiving `PUNCH_ACK`, `net.c` switches its peer target to the Host's direct `IPv4:port` — 60 Hz race packets bypass the server completely (`DIRECT P2P` shown in Network Options).
5. **Automatic Relay Fallback (~20% strict Symmetric CGNAT):** If no `PUNCH_ACK` arrives within `1.5 s`, `net.c` and `vs_host.c` transparently relay room packets through `tools/vs_server.py` (`RELAY` shown in Network Options) with zero user reconfiguration.

### 7.4 Future Verification Strategy
- **Simulated NAT Harness (Python + Headless Linux):**
  - **Cone NAT ↔ Cone NAT:** Local UDP proxy drops unsolicited inbound packets until an outbound packet is sent → verify `PUNCH`/`PUNCH_ACK` succeeds and 2-instance `MT3DX_VS_AI` race relays **0** race packets through `vs_server.py`.
  - **Symmetric NAT ↔ Symmetric NAT:** Local UDP proxy randomizes source port per destination → verify `1.5 s` fallback to relay and clean `0.0 frames` clock lock.
- **Real Hardware Test:** Nintendo Switch on a 4G/5G phone hotspot ↔ Linux/Windows PC on home Wi-Fi (zero port forwarding on either router) racing via 6-digit room code with `DRIVER: AI (ACE)`.

---

## 8. Nintendo Switch `zerotier-nx` Companion Integration (Dual-Socket Hosting & Unicast Discovery)

> **Status: Implemented & Verified** — Works with an unmodified [`zerotier-nx`](https://github.com/UnderwaterOverground/zerotier-nx) Atmosphère sysmodule while keeping Fura3DXPlus 100% MIT licensed (zero ZeroTier/BSL/GPL code embedded).

### 8.1 Root Causes Addressed

1. **Wildcard `0.0.0.0` Bind Bypassed `zerotier-nx` (`SetEagerDualUdp(false)`):**
   - `zerotier-nx`'s Switch `bsd:u` MITM disables eager dual-stack UDP binding on `INADDR_ANY` sockets, so a single host socket bound to `0.0.0.0:27015` never binds inside `zerotier-nx`'s `smoltcp` UDP stack (`ztnx_net_udp_bind` is never called) and incoming ZeroTier packets are dropped.
   - **Fix ([`src/vs_host.c`](../../src/vs_host.c)):** On Switch, `vs_host_open()` queries `ztnx:ctl` for Switch's active ZeroTier IPv4 (`10.147.17.x`) and opens a **second UDP socket `H.zt_fd`** bound explicitly to `<zt_ip>:<port>`. This sets `virtual_only = true` inside `zerotier-nx`'s `VSock::Bind()` and eagerly binds `ztnx_net_udp_bind(port)`. Both `H.fd` (loopback `127.0.0.1` + physical LAN) and `H.zt_fd` (ZeroTier peers) are polled in `vs_host_poll()`, and each `player` records `via_zt` so all replies (`OFFER`, `LOBBY`, `GO`, `RACE`, `PONG`, `CLOSED`) go out the matching socket — allowing **hybrid LAN + ZeroTier lobbies hosted directly from a Switch**.
2. **Broadcast `DISCOVER` Dropped by `zerotier-nx` (`deliver_udp`):**
   - `zerotier-nx`'s userspace netstack only delivers UDP packets whose destination IP matches the node's own address (`self.addrs.contains(&d.dst.ip())`), dropping `255.255.255.255` and `10.147.17.255`.
   - **Fix ([`src/net.c`](../../src/net.c)):** `net_scan()` sends **unicast** `DISCOVER` packets to every active ZeroTier leaf peer reported by `ztnx:ctl` (`GetPeers`) on Switch, plus any IPv4 addresses listed (one per line) in an optional cross-platform `<save>/lan_peers.txt` file (checked with `stat()` first on Switch to avoid Horizon OS `ServiceFs` 202 log spam).

### 8.2 Key Files & Drop-In Fork Porting

| File | Role |
|---|---|
| [`src/ztnx_ipc.h`](../../src/ztnx_ipc.h), [`src/ztnx_ipc.c`](../../src/ztnx_ipc.c) | Pure MIT `libnx` IPC client for `"ztnx:ctl"` (uses Atmosphère `HasService` TIPC cmd `65100` first so Switches without `zerotier-nx` never block; calls `serviceDispatchImpl` cmd `0` `GetStatus` and cmd `4` `GetPeers` on short-lived sessions; no-op stubs on non-Switch platforms). |
| [`src/vs_host.c`](../../src/vs_host.c) | Dual-socket `H.fd` (`INADDR_ANY`) + `H.zt_fd` (`<zt_ip>:<port>`) hosting, per-player `via_zt` routing, and `via_zt`-aware `DISCOVER`/`HELLO` checks. |
| [`src/net.h`](../../src/net.h), [`src/net.c`](../../src/net.c) | `net_set_save_dir()`, `ztnx_get_peers()` + `<save>/lan_peers.txt` unicast `DISCOVER` scanning. |
| [`src/app.c`](../../src/app.c), [`src/menu.c`](../../src/menu.c), [`platform/switch/main_switch.c`](../../platform/switch/main_switch.c) | Startup `zerotier-nx` log line, `ZEROTIER: <ip>` in Network Options & `LAN VERSUS` hosting screen, and automatic ZeroTier IP + room-code fallback in `ONLINE VERSUS` when router UPnP fails (CGNAT/hotspot). |

### 8.3 Usage (Switch Hosting Over ZeroTier)

1. Run `zerotier-nx` on Switch and ZeroTier on PC/Android in the same ZeroTier network.
2. On Switch, open **`LAN VERSUS` → `HOST A GAME`** (fixed port `27015`; Switch displays `ZEROTIER: 10.147.17.X : 27015`) — or **`ONLINE VERSUS` → `HOST ONLINE`** (automatically generates a ZeroTier room code if UPnP fails).
3. On PC / Android:
   - **Direct Join:** Open **`ONLINE VERSUS`** → enter `10.147.17.X` (for Switch `LAN VERSUS` host) or the room code / `10.147.17.X:<port>` (for Switch `ONLINE VERSUS` host) → **`CONNECT`**.
   - **Auto-Discovery in `LAN VERSUS`:** Put `10.147.17.X` on its own line in `output/save/lan_peers.txt` (desktop) or `Android/data/com.furahan.fura3dxplus/files/wmmt/lan_peers.txt` (Android) so `LAN VERSUS` automatically finds the Switch host via unicast `DISCOVER`.

---

## 9. Versus Route-Pick Junction Disconnect Fix (`yt::CBranch` Deadlock)

> **Status: Implemented & Verified** — Fixes the legacy arcade/Super3DX+ crash/disconnect that occurred when any player left or went silent right before or during a highway junction route pick (e.g., Osaka Tonbori's first fork).

### 9.1 Root Cause

1. **Rejected Synthetic Packets in `link_gone_step()` (`src/car.c`):**
   - `CLinx::ReqRecv()` (`0x89eefe8`) verifies `M32(pkt + 0) == SLxPacket::GetSum(pkt)` (the signed-byte sum over bytes `[4..0x277]`) before copying `rc_link_rx[pcb]` into `LX_PCB_ARRAY`.
   - `link_gone_step()` mutated dropped peers' packets (`LX_COUNT`, `LX_POS`, `LX_VEL`, `+0x74` finished flag) without recomputing `+0x00` checksum, causing `CLinx::ReqRecv()` to reject every synthetic packet.
2. **Stalled `yt::CBranch::Exec()` State Machine (`0x8996568`):**
   - Each machine's `SLxPacket` carries `SLxPacketBranch` (`+0x3c`, 32 bytes: `float odo[4]`, `float side[4]`) and `branch_state` (`+0x60`: `1` = waiting, `2` = crossed vote line, `3` = decided).
   - Once the remaining players cross the vote line (`BRANCH_STATE == 2`), `CBranch::Exec()` loops over every rival in `LX_PCB_ARRAY` and **waits forever** if any rival still has `e + 0x60 == 1` (or stays stuck in State 3 if a rival left while in State 2).
   - Because `CAreaProcessorJunction::DecideBranch()` is never called, driving across the physical fork ~1.5–2.5 s later causes `CAreaProcessorJunction::MoveToNext()` to advance into an unpopulated `NULL` area (`versus junction: state 0 (areas 0 0), 0.00 km to the goal` → crash/disconnect).
   - Even for abrupt silent disconnects (without `BYE`), the 5.0 s `TIMEOUT_RACED` / `VS_GONE_RACE` timer is longer than the ~2 s between the vote line and the fork.

### 9.2 Implemented Fix & Fork Porting Steps

1. **Checksum & Neutral Vote State (`src/car.c`):**
   - Add `lx_packet_sum()` matching `SLxPacket::GetSum()` and write `W32(rp, lx_packet_sum(VA(rp)))` in `link_gone_step()`.
   - Set `rp + 0x60` and `e + 0x60` (`LX_BRANCH_STATE`) to `0` (neutral: neither `1` nor `2`) for dropped peers.
2. **Pre-`CBranch::Exec()` Unbiased Consensus Guard (`link_branch_guard()` in `src/car.c`):**
   - Called right before `call(f_8983f64, 1, P.gin_ptr)` in `car_update()` using `RCA(...)`-relative addresses (`BRANCH_PROC`, `BRANCH_STATE`, `BRANCH_EARLY`, `LX_N_OTHERS`) so both Japan and Export dumps work.
   - Immediately clears `CLxRival + 8` (`on the road`) for dropped peers so `CBranch` records `odo = 0` for them.
   - Tracks per-peer `LX_COUNT` liveness (`peer_stall_frames[pcb]`) and how long `CBranch` has waited in State 2/3 (`branch_wait_frames`).
   - When `BRANCH_STATE == 2`, any peer that is dropped (`link_gone`) OR silent during a vote (`branch_wait_frames >= 35 && peer_stall_frames[pcb] >= 25`, or emergency `>= 75` frames) is excluded from blocking the vote: its `e + 0x3c` (`SLxPacketBranch`) is filled with the **exact mean of all active machines** (so `Accumulate()` + `Divide(n_others + 1)` yields the exact unbiased active mean on every surviving machine) and its `e + 0x60` is set to `0`.
   - When `BRANCH_STATE == 3`, any dropped/silent peer stuck at `e + 0x60 == 2` is also cleared to `0` so `CBranch` resets cleanly to State 1 for subsequent junctions.
3. **Reliable Clean Leaves & Host-Closed Safety (`src/net.c`, `src/app.c`):**
   - `net_close()` transmits `BYE` 3× (matching `GO` and `CLOSED`) so UDP packet loss does not delay `car_link_drop()`.
   - When `G.vs_closed` triggers (host closed or went quiet), `src/app.c` immediately calls `car_link_drop()` on rivals so clients never deadlock at a junction during the 3-second notice banner.

### 9.3 Verification
Verified via automated 3-instance headless Linux Versus tests on **Osaka - Tonbori (`ramp 14`, 5 km)** for both **abrupt silent drop (`SIGKILL`)** and **clean leave (`SIGTERM` / `BYE`)** immediately before the opening junction: both surviving machines reached identical branch consensus (`state 2 → 3 → 1`), cleared the fork cleanly at `4.60 km` remaining (zero `0.00 km` crashes), and raced on smoothly.
