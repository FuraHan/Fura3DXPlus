# Fura3DXPlus — Agent & Developer Guide

**Fura3DXPlus** is a custom Nintendo Switch (and Linux/PC) fork of *Wangan Midnight Maximum Tune 3DX+* derived from **Super3DX+ v1.1.2**, **Super3DXPlus-NX**, and **Re3DX+** (MIT licensed source code; user supplies their own legal arcade dump).

---

## Project Identity & Key Metadata

- **Name:** `Fura3DXPlus`
- **Author:** `FuraHan`
- **Switch NRO Target:** `platform/switch/Fura3DXPlus.nro` (staged to `output-switch/switch/Fura3DXPlus/Fura3DXPlus.nro`)
- **Switch Title ID (NACP):** `0100F4A03D000000` (`PresenceGroupId` / `SaveDataOwnerId` / `LocalCommunicationId0`; `AddOnContentBaseId` = `0100F4A03D001000`)
- **Switch Icon:** `platform/switch/icon.jpg` — must stay **256×256, 8-bit RGB, non-progressive baseline JFIF JPEG** (< 128 KB) for Horizon OS & Sphaira forwarder compatibility.
- **SD Card Path:** `sdmc:/switch/Fura3DXPlus/` (isolated from legacy `super3dx*` directories).

---

## Repository Map

| Path | Purpose |
|---|---|
| `src/` | Platform-neutral C engine: `app.c`, `menu.c` / `menu.h` (all 56 menus), `hud.c` / `hud.h` (HUD + `hud_ui_*` primitives), `anm.c` / `anm.h` (2D `.anm` sprite player), `render.c`, `car.c`, `net.c`, `sound.c`, etc. |
| `src/phys/` | Statically recompiled i386 arcade physics (`phys_rc.c`, `rc_addr.h` generated from dump — never commit). |
| `platform/switch/` | Nintendo Switch frontend (`main_switch.c`), POSIX/GLES shims (`nxport.h`), `Makefile`, `build_switch.py`, `icon.jpg`, portable `.devkitpro/`. |
| `platform/sdl2/` | Desktop Linux/Windows/macOS SDL2 frontend (`main_sdl.c`), BGM, movie, wheel helpers. |
| `tools/` | Asset converters (`menupack.py`, `extrapack.py`), physics recompiler (`recomp/`), setup scripts (`setup_switch.py`). |
| `docs/` | Developer docs — especially **`docs/UI_REFERENCE.md`**, `docs/ARCHITECTURE.md`, `docs/SWITCH.md`, `docs/TESTING.md`. |
| `ui-reference/` | Captured 1280×720 UI screenshots (`screenshots/`) + JSON catalogs (`catalog/menu_screens.json`, `ui_design_tokens.json`, `menu_animations.json`). |

---

## Build & Verification Commands

### Linux Build (Fast UI / Feature Iteration)
```bash
python3 build.py exe --target linux
```
Produces `build/linux/Fura3DXPlus` (incremental compiles take ~2 seconds when `phys_rc.o` is cached).

### Headless Linux UI Screenshot Testing (No Window Popups)
```bash
SDL_VIDEODRIVER=offscreen \
MT3DX_AUTOSTART=1 \
MT3DX_GOTO=<MENU_ENUM_ID> \
MT3DX_SHOT=16 \
MT3DX_SHOT_DIR=/tmp/shots \
MT3DX_AUTOQUIT=18 \
./build/linux/Fura3DXPlus Fura3DXPlus-Export/data --save /tmp/test_save --size 1280x720
```
- Use `MT3DX_SCRIPT="<screen>:<@ACTION|x,y>[+];..."` for multi-step UI navigation (`@LEFT`, `@RIGHT`, `@UP`, `@DOWN`, `@OK`, `@BACK`, `@VIEW`, `@PAUSE`).
- Always use a temporary copy of `save/` during automated tests so real user saves aren't modified.

### Nintendo Switch `.nro` Build
```bash
python3 build.py switch
cp -p platform/switch/Fura3DXPlus.nro output-switch/switch/Fura3DXPlus/Fura3DXPlus.nro
```
- Uses the portable devkitPro toolchain in `platform/switch/.devkitpro/` (if `DEVKITPRO` is not set in env).
- **Important:** Always keep `Fura3DXPlus.nro` and `data/phys.img` from the same `gensrc` build, or races will crash with `rc: bad address`.
- If the workspace folder path ever changes, delete stale `.d` dependency files (`rm -rf platform/switch/build`) before rebuilding.

---

## UI & Custom Menu Guidelines

Before adding or editing any menu, read **[`docs/UI_REFERENCE.md`](docs/UI_REFERENCE.md)** and check **[`ui-reference/`](ui-reference/)**:

1. **Prefer `draw_optlist()` (`orow`)** for settings, toggles, sliders (`OK_PCT`), named presets (`OK_STEP`), and sub-menu hubs (`OK_SUB`) — gives instant controller/touch/mouse parity and consistent visuals.
2. **Use `draw_selmenu()` (`SELMENU_*`)** for 2/3/4-disc arcade-style selector hubs (custom discs can be baked in `tools/extrapack.py` or rendered with vector fallback).
3. **Use `hud_ui_begin()` … `hud_ui_end()`** for freeform custom screens (`hud_ui_rect`, `hud_ui_rrect`, `hud_ui_srrect`, `hud_ui_tri`, `hud_ui_button`, `hud_ui_text`).
4. **Coordinate spaces:** `anm_*` uses `640×480`; `hud_ui_*` and `menu_touch` use `1024×768` (`k = 1.6f`). Keep interactive controls inside the central `4:3` safe area so `16:9` Switch and `4:3` displays both work cleanly.
5. **Input abstraction:** Always consume `menu_in` (`dx`, `dy`, `ok`, `back`, `view`, `select`, `tab`) rather than raw SDL keys/buttons so Switch, keyboard, gamepad, and touch all work automatically.

---

## Nintendo Switch Engineering Rules

- **Avoid unnecessary `OpenFile` failures:** Horizon OS / Ryujinx logs `ServiceFs OpenFile failed (202)` on missing files. Always check `stat()` before probing optional files (already guarded in `__wrap_fopen`, `file_exists`, `ao_open`).
- **Random numbers:** Use libnx `randomGet()` under `#ifdef __SWITCH__` (never `/dev/urandom`).
- **Forwarder safety (`main_switch.c`):** Strip quotes on `argv[0]`, ignore empty or `.nro` positional arguments in `argv[1+]`, and fall back to `sdmc:/switch/Fura3DXPlus/` (never fall back to `super3dx*` folders).
- **8 MB main thread stack:** Keep `u32 __nx_main_thread_stack_size = 8 * 1024 * 1024;` for `phys_rc.c`.
- **Save safety:** Keep `__wrap_rename` (removes target before rename to avoid Horizon OS `EEXIST`) and `recover_stranded_tmp_saves`.

---

## Copyright & Hygiene Rules

Never commit copyrighted arcade data or build artifacts:
- `data/`, `Super3DXPlus-*/`, `Fura3DXPlus-*/`, `output-switch/`, `build/`, `.super3dx/`, `*.nro`, `*.elf`, `*.nacp`
- Generated game-derived sources: `src/*db.h`, `src/spriteids.h`, `src/story*.h`, `src/phys/phys_rc.c`, `src/phys/rc_addr.h`
- Keep `LICENSE` and `NOTICE.md` intact with upstream attributions to Super3DX+ (`smolderyguest`), Super3DXPlus-NX (`Holymagi`), and Re3DX+ (`Allannn-sudo`).
