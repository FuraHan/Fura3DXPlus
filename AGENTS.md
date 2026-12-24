# Fura3DXPlus — Agent & Developer Guide

**Fura3DXPlus** is a Nintendo Switch, Android and desktop fork of *Wangan Midnight Maximum Tune 3DX+*, derived from Super3DX+ v1.1.2, Super3DXPlus-NX and Re3DX+ (MIT source; users supply their own legal arcade dump).

This file holds the rules most tasks need. Read the matching section of `docs/dev/AGENT_REFERENCE.md` **before** you:
- edit menus or any on-screen UI (§UI), Switch code (§Switch), netcode, `menu_extra.bin` sprites, disc art or `src/phys/` (§Area invariants)
- sync from upstream (§Area invariants)
- write a feature guide (§Feature guides)
- need the full repo map, output layout, editions or setup commands

## Layout

`src/` is the shared C engine (`src/phys/`: recompiled arcade physics). Frontends are in `platform/switch/`, `platform/android/` and `platform/sdl2/`. `output/` (gitignored) is the single shared data and binary tree; never duplicate `output/data/` per platform. Throwaway or exploratory work goes in `experimental/` (gitignored but for the PS3 / PSP ports' sources), never in tracked dirs.

**Editions:** one tree builds Full, Lite, Mini and Micro. Any Fura-only feature must be compiled out of Lite (`#ifndef FURA_LITE`).

**Never read whole:** `src/phys/phys_rc.c` (18 MB), `platform/switch/dkgl_dksh.c`, `src/fura_discs_bin.h`, `src/*db.h`, `src/story*.h`, `src/spriteids.h`, the root `Cargo.lock`. Search `src/menu.c` (~18k lines) and `src/app.c` (~12k) first, then read ranges.

## Task → read these docs (don't read all of `docs/`)

| Task | Read first |
|---|---|
| Menus / UI / touch | `docs/dev/UI_REFERENCE.md`, `ui-reference/README.md` |
| Switch frontend / rendering | `docs/platforms/SWITCH.md`, `docs/platforms/DEKO3D_SWITCH.md` |
| Android | `docs/platforms/ANDROID.md` |
| PS3 / PSP ports | `docs/platforms/PS3_PSP.md`, `experimental/README.md` |
| Build / setup / output layout | `docs/platforms/UNIFIED_SETUP.md`, `docs/BUILDING.md` |
| Editions / Setup GUI / data size / icon ribbons | `docs/features/EDITIONS.md` |
| Versus / LAN / online | `docs/features/CROSSPLATFORM_NET.md`, `docs/VERSUS.md` |
| Binding a key / button / menu action | `docs/dev/BUTTON_MAP.md` (what is already used; add the new use there) |
| Platform adaptation (PC vs handheld, pause, pacing) | `docs/dev/MULTIPLATFORM_RULES.md` |
| Split-screen / input | `docs/features/LOCAL_MULTIPLAYER.md`, `docs/INPUT.md` |
| Free roam / custom maps / DLC | `docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md`, `docs/features/DLC_SYSTEM.md`, creator tools: `docs/features/DLC_KIT.md` |
| DLC courses (custom routes, tracks) | `docs/features/CUSTOM_COURSES.md` |
| Camera modes / Free Cam | `docs/features/CAMERA_MODES.md` |
| Replay | `docs/features/REPLAY_SYSTEM.md` |
| Physics / recompiler / game builds | `docs/ARCHITECTURE.md`; overriding recompiled functions: `docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md` §1a |
| Testing hooks (`MT3DX_*`), headless screenshots | `docs/TESTING.md` |
| Performance work | `docs/dev/OPTIMIZATION.md` |
| Roadmap / version history | `docs/fura/ROADMAP.md`, `CHANGELOG_FURA.md` |

## Build

- Linux (fast loop): `python3 build.py exe --target linux && python3 build.py package --target linux`
- Switch: `python3 build.py switch`
- Several platforms, reusing `output/data/`: `python3 setup.py --mode build --platforms linux,switch`

Keep the binary and `output/data/phys.img` from the same `gensrc`, or you get `rc: bad address`. For headless runs always use a temp copy of `output/save/`, never the real save.

## Multi-Platform Adaptation Rules

When touching menus, controls, multiplayer or rendering:
- Use the `app.h` capability flags (`app_pad_only`, `app_pad_pair_row`). Never hardcode PC-only assumptions (keyboard) in shared `src/`.
- `1P` / `START` / `P` must always be able to pause Local Multi, even in Full-CPU mode.
- Never assume 16.7 ms frames or fast log writes; Switch handheld GPUs need a reduced split-screen draw range (`#ifdef __SWITCH__`).
- Consume `menu_in`, never raw SDL keys/buttons. Every custom button needs a touch hitbox.

## Finishing a feature

- **Tests:** add its manual-test entries (a numbered step, the expected output, the platform it needs) to the "Manual checklist" in `docs/TESTING.md`, and list them in the session reply.
- **NPC Versus** counts as a single-player mode: a single-player feature must also be offered there (`freecam_local_ok()`, seat 0).
- **Feature Documentation Rule:** a feature that works, or is verified to be theoretically possible, gets its own guide under `docs/features/` (platforms: `docs/platforms/`), created or updated.

## Copyright & Hygiene Rules

Never commit copyrighted arcade data, third-party game assets (test maps stay private) or build artifacts:
- `output/`, `data/`, `Super3DXPlus-*/`, `Fura3DXPlus-*/`, `output-switch/`, `build/`, `.super3dx/`, `*.nro`, `*.elf`, `*.nacp`, `*.apk`
- Generated game-derived sources: `src/*db.h`, `src/spriteids.h`, `src/story*.h`, `src/phys/phys_rc.c`, `src/phys/rc_addr.h`, `src/phys/rc_fn.h`
- Keep `LICENSE` and `NOTICE.md` intact with upstream attributions to Super3DX+ (`smolderyguest`), Super3DXPlus-NX (`Holymagi`), and Re3DX+ (`Allannn-sudo`).

## Handover Note Rule (mandatory for every agent)

`HANDOVER.md` and `docs/fura/SESSION_LOG.md` are **local, not in git**. On a fresh clone they are missing: create them.

- At the start of every session read `HANDOVER.md`, if it exists.
- Before finishing any session that changes code, tools, data formats or docs, **update `HANDOVER.md`** (project state and open items) and add a new entry at the top of `docs/fura/SESSION_LOG.md`. Never record copyrighted data or private paths.
- A new hard invariant goes in this file if it affects most tasks, otherwise in `docs/dev/AGENT_REFERENCE.md` §Area invariants.
- If you delegate to another agent, tell it to follow this same rule.
