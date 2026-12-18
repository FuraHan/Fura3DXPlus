# HANDOVER — Fura3DXPlus

> **Every agent: read this file first, and update it before you finish any session that changes code, tools or docs.**
> Keep entries short and factual. Newest session on top of the "Session log". Never put copyrighted arcade data, GTA SA files or paths to private dumps here.

## Project snapshot
- Fork of Super3DX+ (see `AGENTS.md` / `GEMINI.md` for rules, build commands, platform rules).
- Remotes: `origin` = FuraHan/Fura3DXPlus (push only when the user asks), `upstream` = smolderyguest/Super3DXPlus (**never push**).
- Latest tag: `v1.3.1` (Lite edition, Rust Setup GUI, touch parity, Switch deko3d fixes). `v1.3.0` (Open Free Roam, DLC maps) stays as released — never move published tags. Commit only when the user says so, authored solely by the user (no Co-Authored-By).
- Editions: **Full** (default) and **Lite** (`-DFURA_LITE` / `--edition lite`, 100% vanilla + core fixes; Switch Title ID `0100F4A03D000001`, Android `com.furahan.fura3dxplus.lite`). Lite must never include Fura-only features/art.
- Setup GUI: `tools/setup_gui/` (Rust, eframe/egui) → `output/Fura3DXPlus-Setup`; launched by `setup.sh` / `setup.bat` (`--cli` fallback).

## Hard invariants (easy to break)
- `output/` is gitignored and is the single shared data/binary tree. Do not commit `output/`, GTA SA material, `src/*db.h`, `src/spriteids.h`, `src/phys/phys_rc.c`, `*.nro`, `*.apk`.
- `phys.img` and the binary must come from the same `gensrc` build (else `rc: bad address`).
- Switch: touch comes from libnx (`main_switch.c`, `WMMT_DK`); renderer is `platform/switch/dkgl.c` (deko3d GLES2 shim). Descriptor limits: `MAX_TEX 16384`, `MAX_SAMPLERS 256` (deduplicated, `dk_tex.samp_id`).
- `src/phys/rc_fn.h` is generated (`tools/recomp/mkrcfn.py`, game-derived addresses): never commit. A `phys_rc.o` must be rebuilt when `rc_runtime.h` or `rc_fn.h` change (the build scripts check this), or NATIVE custom-map physics silently does nothing.
- `src/fura_discs_bin.h` is generated (`python3 tools/pack_fura_discs.py --gen-header src/fura_discs_bin.h`) from original PIL art (no arcade content) and tracked. Regenerate if disc/title art changes.
- Menus: use `menu_in`, `draw_optlist`, touch hitboxes must exist for every custom button (see `docs/dev/UI_REFERENCE.md`).

## Session log
### Open Roam: really free; TRAFFIC pill (2026-12-18)
- **Request:** Open Roam was FREE DRIVE with the junction boards removed. It should be full free roaming: no route, no stopping when driving backwards, no route indicator, and a traffic on/off option (stock cities only). FREE DRIVE stays a time attack without a limit.
- **Reverse limit:**
  - Found by a headless U-turn on C1: the car stopped dead about 27 m back, wheels spinning. The cause is the arcade's `CSlitAdv::LimitReverse`.
  - Fix: `cmapphys_roam(machine)` in `src/cmapphys.c` answers it with "not limited" for the player's slit (+0x7b4). `car_start` attaches it for unchained races; `car_movie_start` and `cmapphys_detach` drop it.
  - Verified: about 2 km driven backwards, with area streaming and rendering fine.
- **Route sign:** `c->race.sign = 0` next to `jct_state = 0` when unchained (`car.c`). This removes both the sign and its chime.
- **TRAFFIC pill:**
  - On `MENU_VS_AREA` when `vs.free && fr_rules == 0` (`roam_traffic_key_on`), at `traffic_key()`. VIEW or a tap toggles it. Saved as the `roamtraffic` option key (`now[107]`), default on.
  - OFF: `car_set_roam_traffic(0)` makes `car_start` zero `COtherGen` +0xb8 (its car count), and the oncoming cars are hidden.
  - DLC maps launch with traffic on (`car_set_roam_traffic(1)`). Their course traffic is hidden as before.
- **Traffic finding** (doc §0): FREE DRIVE / Open Roam traffic is light by the arcade's own tables. It's a versus disposal table, and `DriveLife` spawns from a distance schedule. v1.3.0 is the same. The oncoming lane's cars are what's mostly seen. Not a bug that was introduced.
- **Also:**
  - The lab's FREE DRIVE sets `fr_rules = 1`.
  - `MT3DX_CMAP_STEER` works in Open Roam, and `roam:` log lines come from `MT3DX_CMAP_LOG`.
  - Docs: `OPEN_FREEROAM_AND_CUSTOM_MAPS.md` §0, `TESTING.md`, `CHANGELOG_FURA.md`.
- **Verified here (Linux headless):**
  - U-turn and long reverse drive.
  - The pill renders ON and OFF next to DLC MAPS. VIEW and a tap both toggle it and it is saved.
  - OFF: 204/204 log lines with 0 traffic and 0 oncoming cars. ON: oncoming cars back.
  - Sandbox stairs unchanged.
  - Builds: Full and Lite Linux, Switch `.nro`.
- **Not tested:**
  - Switch and Android runtime.
  - Driving backwards to a non-loop course's end (Wangan / Yokohane ends): what the arcade does there is unknown.
- **Known, left:** the `fr_launch_req` stock-city time-attack path (`MT3DX_FR_MAP=0..4` only) is cleared to chained at race start; it isn't reachable from the menus.

### Custom map NATIVE physics: rigid chassis (2026-12-18)
- **Bug** (user video, GTA SA LS airport ramps, NATIVE):
  - The car pitched up to 65°, stalled in mid-air, then drove on rolled over.
  - Cause: the wheels followed the ground independently. The GTA ramps have no real side walls, so one wheel rode the ramp's side edge 4.8 m up while the other three stayed down. The arcade's `CTouch` got an impossible plane.
- **Fix** (`src/cmapphys.c`):
  - `chassis_ground` wraps `wheel_ground` with limits: twist 60 cm (only the median outlier moves: a high wheel slips off, a low one hangs), roll 35°, pitch 30°. A high wheel is held only in the air.
  - Buried wheels climb onto a ramp they were pushed under. In flight the car keeps one attitude (`flight_attitude`).
  - The wheel layout comes from the first positions (`wheel_layout`).
  - Wall ends act as posts only if they are upright (`tri_slice_ends`): a ramp's side stopped a 190 km/h car dead.
  - The step reach adds the slope's climb per frame, and placement searches 1.5 m up (a reset onto a ramp dropped the front wheels through it).
- **Docs:** doc §1a "Rigid chassis", `TESTING.md` (`MT3DX_CMAP_AT` test hook in `app.c`, the `pr=` log field), `CHANGELOG_FURA.md`.
- **Verified here** (Linux headless; logs plus a screenshot sheet):
  - LS ramps: 6 approaches (along the edge, straight, angled, low speed). The edge case went from 65°/34° to ≤ 39°, which is now only a real mid-air crash into the runway-end fence, and it recovers.
  - Jumps hold their attitude.
  - LS steep street: 29°, was 65°.
  - Sandbox stairs, ledge, ramp, hill and corner: unchanged.
  - Full and Lite Linux build.
- **Not tested:** Switch and Android runtime, pad or wheel feel. The tuning constants (`TWIST_DU`, `ROLL_TAN`, `PITCH_TAN`) may want adjusting by feel.

### Custom map NATIVE physics, experimental (2026-12-18)
- **What:** custom maps can now run the arcade's own `CMachine` on the map (GAMEPLAY > CUSTOM MAP PHYSICS: NATIVE, the default; CLASSIC is the v1.3.0 projection). Full only.
  - Design, offsets, override table and ground/wall rules: [`docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md) §1a.
- **Override mechanism:**
  - `tools/recomp/mkrcfn.py` generates `src/phys/rc_fn.h` (gitignored). It is run by `build.py`, `build_apk.py`, `build_switch.py` and `pipeline.py --phys`.
  - `RC_ENTRY` in `rc_runtime.h` calls `rc_on_override` only for those addresses, chosen at compile time.
  - Handler: `src/cmapphys.c`, which overrides 7 functions plus the placement calls.
  - `phys_rc.o` recompiles once after pulling this; no gensrc is needed.
- **Hitboxes and ground:**
  - Steps up to 35 cm (kerbs, medians, stairs) are climbed. Faces flush with or buried under the floor are ignored. Ledges and buildings are walls.
  - The outline-through-wall test uses the line from the last centre (it fixes cars wedging at building corners).
  - Wheel climb rate comes from the slope, so there are no hops on kerbs; wheels leave the ground only when it falls away faster than gravity.
- **Fixes:**
  - Custom-map exhaust fire: `effects_reset()` now runs after `G.race_pack` in `app.c`.
  - CLASSIC tyre marks and smoke are carried to the shown car (`effect_to_map`).
  - `build.py switch` removes a stale `platform/switch/build*/phys_rc.o`. Found because the Switch object lacked the hooks: the old build folder had no `phys_rc.d`.
- **Sandbox pack** (`tools/pack_custom_map.py`): new Kerbs & Stairs and 60 cm Ledge areas, spawns 4 and 5. Regenerate with `python3 tools/pack_custom_map.py --make-sample output/dlc_packs/fura_sandbox.F3DLC`, then install it (the local `output/dlc/fura_sandbox` was regenerated this way).
- **Verified here (Linux, headless):**
  - Wall, corner, kerb, median, stairs, ledge, ramp and hill tests (see doc §1a), plus GTA SA Los Santos.
  - The GAMEPLAY row, and the `cmapphys` save key.
  - Builds: Full and Lite Linux, Switch Full/Lite `.nro` (Full `phys_rc.o` references `rc_on_override`, Lite has no `cmapphys`), Android arm64 Full/Lite and armv7 Full.
- **Not tested:** Switch and Android runtime, pad or wheel feel, GTA SA LV/SF/Country/All.

### Per-build runtime pass + Android 32-bit / TV (2026-12-18)
- **Android:**
  - New `--abi armv7` (in `build.py`, `setup.py`, `build_apk.py`) builds the separate `*-armv7.apk`. It is GLES only, and `phys_rc.c` is built with `-fno-vectorize -fno-slp-vectorize` to keep the physics exact.
  - `--abi all` builds both APKs.
  - `vkgl.c`: Vulkan handle macros fix 32-bit truncation.
- **Android TV:**
  - Manifest: leanback launcher plus a banner (`tv_banner()` generates it), touchscreen/gamepad declared optional, `glEsVersion` 2.0.
  - `MainActivity`: D-pad center / Enter → A, Menu / Play → START, and touch UI off without a touchscreen.
- **GLES 2 fallback:** `egl_init` (ES 3 → ES 2) and `render_init`, which accepts the ES 3 core VAO procs and fails cleanly without VAOs (a no-VAO path is planned).
- **Switch:** `dkgl` lean barriers (OPTIMIZATION R1/R2) behind `lean_barriers.txt`. They are off by default, and the default path is unchanged.
- **Docs:** `docs/dev/OPTIMIZATION.md` per-build notes, `ANDROID.md` §7, `DEKO3D_SWITCH.md` §5.
- **Verified here:**
  - Linux full and Lite builds, plus a smoke screenshot.
  - Switch `.nro` builds.
  - arm64, armv7 and Lite armv7 APKs build. aapt2 badging shows leanback, the banner and gl-es 2.0, and `libwmmt.so` is ELF32 ARM.
- **Not tested** (no device here): see Open items.
- **Linux/NVIDIA:** a segfault in `libEGL_nvidia` at quit after a race is pre-existing. Quitting from the menus is clean. Not fixed.

### Repo tidy (2026-12-18)
- Upstream-safe reorganization: every path shared with upstream Super3DX+ (`tools/`, flat `docs/*.md`, `build.py`, `setup.*`) stays put so `git merge upstream` keeps working. Fura-only files were grouped: `ROADMAP.md` → `docs/fura/ROADMAP.md`; `docs/UI_REFERENCE.md` and `docs/OPTIMIZATION.md` → `docs/dev/`; `setup-switch.sh/.bat` → `scripts/` (they now `cd` to the repo root). All links and mentions updated; `docs/README.md` has new `dev/` and `fura/` sections.
- Local-only cleanup (untracked): stale Switch debug `.nro/.elf/.nacp`, `platform/switch/build-debug*/`, old `build/backup-pre-*.tar.gz`, a stray root PNG.
- Pushing: never push unless the user explicitly asks (usually after a tag).

### Agent manuals + optimization audit (2026-12-18)
- Added `CLAUDE.md` (imports `AGENTS.md` + `HANDOVER.md`, plus Claude-only rules: commit policy, reading budget, build/test facts). `AGENTS.md` gained an editions note, a **Task → docs** routing table, a large/generated-files list and repo-map rows for `tools/setup_gui/` and `test/`.
- New `docs/dev/OPTIMIZATION.md` (linked from README, docs/README, ARCHITECTURE, AGENTS).
- Build speedups (verified): Switch `make -j` (header-touch rebuild 28 s → 14 s); `build.py exe` uses `-MMD` `.d` files (touching `collide.h` recompiles 3 files instead of 42); Android `build_apk.py` compiles per-object in parallel into `build/android*/obj/game/` (17 s → 7 s cold, 2 s no-op).
- Observed in a headless Linux shot of MENU_VS_SEL (37): a noisy strip at the very top of the frame; not investigated (unrelated to the build-script changes).

### Commit + v1.3.1 release (2026-12-18)
- Split post-v1.3.0 work into 6 commits (lite, setup GUI, touch, switch fixes, embedded discs, handover) and pushed `main`.
- Bumped version to 1.3.1 (`src/menu.h` PORT_VERSION, Switch Makefile/`build_switch.py`, Android version code 14, macOS plist, setup GUI); ROADMAP: added `v1.3.1` as released, Custom Routes moved to `v1.3.2`, Replay/QoL to `v1.3.3`; CHANGELOG_FURA `v1.3.1` entry. Tagged `v1.3.1`.

### Switch fixes + persistent play-hub discs + handover
- **Switch white textures (GTA SA maps / intermittent white UI)** — `dkgl.c`: `MAX_TEX` 2048→16384 (GTA SA full map has ~6k textures; overflow fell back to the white texture), buffers/VAOs/free-lists/img slabs raised; full barriers + L2/descriptor invalidation after every copy/blit/mipmap; sampler descriptors deduplicated (256 slots, indexed by `samp_id`); deleted texture IDs are retired for a frame (`alive = 2`, released in `drain_defer_slot`) so a reused ID can never overwrite a descriptor the GPU is still reading; `glGetIntegerv` now answers `GL_CURRENT_PROGRAM`, blend/depth state (HUD `el_apply` read `GL_CURRENT_PROGRAM` = 0 on deko3d, which could drop the program after `el_end()` → missing HUD pieces such as route-sign indicator). **Not hardware-tested yet** — ask the user to verify on a Switch.
- **Indicator missing but sound plays** — same root cause (`glGetIntegerv(GL_CURRENT_PROGRAM)` returned 0 on deko3d so the HUD restored program 0 after `el_apply`); plus on custom free-roam maps the phantom C1 turn-sign chimes are now muted (`app.c`, `!G.fr_custom_map`).
- **Play-hub 3 discs text-only on release builds** — art now embedded in the binary (`src/fura_discs_bin.h`, loaded by `anm.c` `extra_load` for any id missing from `menu_extra.bin`; skipped for Lite). `tools/extrapack.py` already bakes the same art for fresh data builds.
- Added this `HANDOVER.md` + rule in `AGENTS.md` / `GEMINI.md`.

### Earlier (see git log / `CHANGELOG_FURA.md`)
- Lite edition, Rust setup GUI, Switch deko3d touch + full touch audit, v1.3.0 release zips (private data zip stays local).

## Open items / ideas
- **Open Roam:** on hardware, drive a stock city backwards (Switch/Android), toggle TRAFFIC with touch, and try the ends of the non-loop areas going backwards.
- **Custom map NATIVE physics:**
  - Hardware-test on Switch and Android: drive the sandbox stairs/ledge/ramp and a GTA SA map, and watch for `rc: bad address` or freezes.
  - Tune the feel with a pad and wheel, including the rigid-chassis limits (`TWIST_DU` 6, `ROLL_TAN` 35°, `PITCH_TAN` 30° in `cmapphys.c`).
  - Re-drive the GTA SA LS airport ramps (the bug video) on hardware.
  - Try GTA SA LV/SF/Country/All.
  - Possible follow-ups: per-surface grip (`N.surf` is tracked but not fed to the tyres), and a wall normal from the mesh for one-sided faces.
- Device-test the Android armv7 APK (32-bit phone / TV box), Android TV remote-only navigation, the ES 2 fallback (ideally a Mali-400 / Adreno 3xx), and an arm64 regression check.
- Switch A/B of `lean_barriers.txt` (perf CSV + large DLC map load time, watch for white textures / missing reflections). Make it the default if clean.
- Hardware-verify Switch fixes above (white UI, DLC map textures, route indicator).
- P2P online NAT traversal deferred by the user.
- Runtime optimizations still planned (see `docs/dev/OPTIMIZATION.md`): R3 Switch background loader, R4 menu sprite pre-warm, A2 Android no-VAO path.
- Roadmap: see `docs/fura/ROADMAP.md`.

## Handy commands
```bash
python3 build.py exe --target linux          # fast Linux build (build/linux/Fura3DXPlus)
python3 build.py switch                      # deko3d .nro (needs platform/switch/.devkitpro)
python3 build.py switch --edition lite       # Lite
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_SCRIPT="37:@OK" MT3DX_SHOT=120 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=125 \
  build/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1280x720   # 37 = MENU_VS_SEL
```
