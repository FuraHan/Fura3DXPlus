# HANDOVER — Fura3DXPlus

> **Every agent: read this file first, and update it before you finish any session that changes code, tools or docs.**
> Keep entries short and factual. Project state, invariants and open items live here; each session's details go in `docs/fura/SESSION_LOG.md`. Never put copyrighted arcade data, third-party game files or paths to private dumps here.

## Project snapshot
- Fork of Super3DX+ (see `AGENTS.md` / `GEMINI.md` for rules, build commands, platform rules).
- Remotes: `origin` = FuraHan/Fura3DXPlus (push only when the user asks), `upstream` = smolderyguest/Super3DXPlus (**never push**).
- Latest tag: `v1.3.4` (sync with upstream Super3DX+ 1.2.4 + 1.3.0; local, not pushed). `v1.3.3` (DLC courses), `v1.3.2` (Free Cam, replay) and `v1.3.1` (Lite edition, Rust Setup GUI, touch parity, Switch deko3d fixes) stay as released. `v1.3.0` (Open Free Roam, DLC maps) stays as released — never move published tags. Commit only when the user says so, authored solely by the user (no Co-Authored-By).
- Editions: **Full** (default) and **Lite** (`-DFURA_LITE`; `build.py --lite`, or `setup.py --edition lite`; 100% vanilla + core fixes; Switch Title ID `0100F4A03D000001`, Android `com.furahan.fura3dxplus.lite`). Lite must never include Fura-only features/art.
- Setup GUI: `tools/setup_gui/` (Rust, eframe/egui) → `output/Fura3DXPlus-Setup`; launched by `setup.sh` / `setup.bat` (`--cli` fallback).

## Hard invariants (easy to break)
- Upstream sync is a content sync (unrelated histories): last synced upstream commit `6c9db1b` (`v1.3.0` + 3). Next time diff from that commit. Upstream's tag names clash with ours: always `git fetch upstream --no-tags`.
- Fura sprite ids in `menu_extra.bin` are `EX_DISC+30..33` and `EX_TITLE+60..63` (upstream uses the lower ones).
- STUN / TURN / punch packets go only on the main host socket `H.fd`, never `H.zt_fd`.
- `output/` is gitignored and is the single shared data/binary tree. Do not commit `output/`, third-party game assets (test maps stay private), `src/*db.h`, `src/spriteids.h`, `src/phys/phys_rc.c`, `*.nro`, `*.apk`.
- `phys.img` and the binary must come from the same `gensrc` build (else `rc: bad address`).
- Switch: touch comes from libnx (`main_switch.c`, `WMMT_DK`); renderer is `platform/switch/dkgl.c` (deko3d GLES2 shim). Descriptor limits: `MAX_TEX 16384`, `MAX_SAMPLERS 256` (deduplicated, `dk_tex.samp_id`).
- `src/phys/rc_fn.h` is generated (`tools/recomp/mkrcfn.py`, game-derived addresses): never commit. A `phys_rc.o` must be rebuilt when `rc_runtime.h` or `rc_fn.h` change (the build scripts check this), or NATIVE custom-map physics silently does nothing.
- `src/fura_discs_bin.h` is generated (`python3 tools/pack_fura_discs.py --gen-header src/fura_discs_bin.h`) from original PIL art (no arcade content) and tracked. Regenerate if disc/title art changes.
- Menus: use `menu_in`, `draw_optlist`, touch hitboxes must exist for every custom button (see `docs/dev/UI_REFERENCE.md`).

## Session log
Each session's entry lives in [`docs/fura/SESSION_LOG.md`](docs/fura/SESSION_LOG.md), newest on top. Read the entries for the area you are working on when a task continues earlier work.

## Open items / ideas
- **DLC Kit (`v1.3.5`, branch `feat/1.3.5-dlc-kit`):** try the GUI by hand and run checklist K1-K9 (`docs/TESTING.md`). `tools/dlc_kit/src/mesh.rs` and `tools/pack_custom_map.py` must change together (`cargo test -p dlc_kit` compares them). Still to build: live track minimap, per-track sky / fog, saved replays (plan order). The packers' `minimap.png` covers a square of side `max span / 0.9` centred on `minimap_bounds`, +x right, +z up.
- **Upstream 1.3.0 sync (v1.3.4, branch `sync/upstream-1.3.0`, not yet merged into `main`):** run checklist U1-U11 in `docs/TESTING.md`. Switch HTTPS (`switch-curl`), relay, ZeroTier hosting beside punch, and Android online / save picker are not hardware-tested.
- **DLC courses (v1.3.3):** run checklist C1-C10 in `docs/TESTING.md` (Tier A route, Tier B circuit with a pad / wheel, laps, splits, finish, RESTART) and on Switch / Android with touch. Not built: Blender course exporter, sky / fog / lighting, a minimap with the gates, rivals and traffic on tracks, saved splits. Check on hardware that a Tier B finish ends the race (sound off, result page, back to the menus on OK) and that Tier A's result page shows its own name and times. Tier A's `start_m` is metres along the area's own road: check a new route's start by driving it.
- **Replay in NPC Versus (v1.3.2):** race one, pause, REPLAY; the CPU car must replay too, and CONTINUE must resume the race (checklist N1-N4 in `docs/TESTING.md`).
- **Replay (v1.3.2):** on PC, race a minute, pause, press REPLAY and check play / pause, `0.5×` `1×` `2×`, the timeline (mouse drag), `FROM START`, the cameras `DRIVEN` / `TRACKSIDE` / `DRONE` / `ORBIT` / `FOLLOW`, and that leaving returns to the pause menu and the race goes on. On Switch and Android do the same with pad and touch. Not built: saved `.f3rep` files and the browser (needs a race-setup snapshot, see `docs/features/REPLAY_SYSTEM.md`).
- **QoL (v1.3.2):** see `FPS + MS` (debug options), `SPEED UNIT: MPH` on the arcade plate and the touch HUD, the camera distance (`V`) per camera, and `BACK UP SAVE` (the toast and the `backups/` folder) on hardware.
- **Gallery photos (v1.3.2):** on Switch take a photo in the Free Cam while the game runs as an application (title takeover) and check the Album; from the applet (hbmenu album) it should say `NOT IN THE GALLERY`. On Android 10+ check `Pictures/Fura3DXPlus` in the gallery.
- **Free Cam capture / NPC Versus (v1.3.2):** on Switch and Android, take a photo with the shutter and check the file lands in the save folder (`captures/photos`); video recording on Switch / Android is still to do (`CAN_RECORD 0` in `src/capture.c`). On Windows test a recording (`_popen` + ffmpeg). On any platform open the Free Cam from an NPC Versus pause menu and leave it.
- **Free Cam (v1.3.2):** on Switch and Android, open it from the pause menu and check the pad's two-stick flight, the touch sticks / `UP` / `DOWN` / pills (and the Android back key), freeze / run, and AUTO PILOT / CPU on a stock city. On PC, try the keyboard and the right-drag look by hand. Not yet done: hand-test of the AUTO hand-back when you exit while the car is moving, and a race that ends (goal / time up) while the scene runs.
- **Open Roam:** on hardware, drive a stock city backwards (Switch/Android), toggle TRAFFIC with touch, and try the ends of the non-loop areas going backwards.
- **Custom map NATIVE physics:**
  - Hardware-test on Switch and Android: drive the sandbox stairs/ledge/ramp and a big test map, and watch for `rc: bad address` or freezes.
  - Tune the feel with a pad and wheel, including the rigid-chassis limits (`TWIST_DU` 6, `ROLL_TAN` 35°, `PITCH_TAN` 30° in `cmapphys.c`).
  - Re-drive the big test map's tall jump ramps (the bug video) on hardware.
  - Try the other big test-map regions and the whole-map load.
  - Possible follow-ups: per-surface grip (`N.surf` is tracked but not fed to the tyres), and a wall normal from the mesh for one-sided faces.
- Device-test the Android armv7 APK (32-bit phone / TV box), Android TV remote-only navigation, the ES 2 fallback (ideally a Mali-400 / Adreno 3xx), and an arm64 regression check.
- **Big DLC map load time on Switch:** works (D1-D3 passed) but `big_map_all` fills in slowly at 4 MB a frame (`FR_STEP_BYTES`). Ideas: a bigger step on Switch, nearest chunks first, or R3 (background loader).
- Switch A/B of `lean_barriers.txt`, now only R1 (the per-frame copy barriers): perf CSV, watch for missing reflections. Make it the default if clean.
- Hardware-verify the Switch fixes (white UI, DLC map textures, route indicator; see "Switch fixes" in `docs/fura/SESSION_LOG.md`).
- P2P online NAT traversal deferred by the user.
- Runtime optimizations still planned (see `docs/dev/OPTIMIZATION.md`): R3 Switch background loader, R4 menu sprite pre-warm, A2 Android no-VAO path.
- `ui-reference/catalog/menu_screens.json` lacks the Fura screens 56..60 (`MENU_LOCAL_SETUP`, `MENU_NPC_VS`, `MENU_DLC`, `MENU_LAB`, `MENU_FREEROAM`): add entries (and screenshots) and drop the "not catalogued yet" notes in `GEMINI.md`, `docs/dev/UI_REFERENCE.md` and `ui-reference/README.md`.
- Roadmap: see `docs/fura/ROADMAP.md`.

## Handy commands
```bash
python3 build.py exe --target linux          # fast Linux build (build/linux/Fura3DXPlus)
python3 build.py switch                      # deko3d .nro (needs platform/switch/.devkitpro)
python3 build.py switch --lite               # Lite
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_SCRIPT="37:@OK" MT3DX_SHOT=120 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=125 \
  build/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1280x720   # 37 = MENU_VS_SEL
```
