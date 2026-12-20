# Session log — Fura3DXPlus

> Moved out of `HANDOVER.md` so it is not loaded into every agent session. Newest session on top. Keep entries short and factual. Never put copyrighted arcade data, third-party game files or paths to private dumps here.

### v1.3.5: release (2026-12-20)
- The user tested the features on Linux; version bumped and tagged. Saved replays moved to later.

### v1.3.5 (in progress): hidden rival cars on custom maps (2026-12-20)
- **Fixed:** Blackbird and the other rival cars read `CARDB_TYRES` past its end on custom maps and local split (car on its side in NATIVE); now `cardb_base_pack`. A custom map also crashed if that car's model was not loaded yet (`load_sync` added).
- **Verified on Linux (headless):** Blackbird and a normal card launch level on the hitbox circuit. Local split not run. Linux and Lite build.

### v1.3.5 (in progress): track top speed 999, hitbox test pack (2026-12-20)
- **Fixed:** on custom maps and tracks a reset / RESTART counted the jump as speed (59131 km/h, shown as 999), and the top speed was not cleared per track run.
- **Local only:** `output/make_hitbox_circuit.py` builds `fura_hitbox_circuit` (test circuit, collision separate from visuals, day + night).
- **Verified on Linux (headless):** forced reset in native and classic physics; solid and invisible blocks stop the car, the ghost block does not. Linux and Lite build.

### v1.3.5 (in progress): custom map minimap, sky and fog (2026-12-20)
- **Built:** `hud_set_custom_map` draws `minimap.png` in the arcade's window (car from `car.c`, track gates); `sky_day` / `sky_night` and a new `fog` key on custom maps and tracks; Kit fog check and `+ fog` button.
- **Fixed:** the packers' and the editor's `minimap.png` was mirrored; now row 0 = min z (nothing released had drawn it).
- **Local only:** `output/import_gtasa.py --radar` draws the GTA SA packs' minimaps from the game's radar tiles (gitignored; no GTA data in the repo). The installed packs are updated; their `.F3DLC` copies are not.
- **Verified on Linux (headless):** sandbox orientation, circuit gates, Los Santos radar, pack fog and night sky; Linux, Lite, Switch and Android build. **Not tested:** Switch / Android hardware.
- **Next:** saved replays.

### v1.3.5 (in progress): DLC Kit (2026-12-20)
- **Plan (user):** Kit + live track minimap, per-track sky / fog, saved `.f3rep` replays; Rust mesh builders later behind a byte-diff test. `sync/upstream-1.3.0` fast-forwarded into `main` (not pushed); work on `feat/1.3.5-dlc-kit`.
- **Built:** root Cargo workspace (lockfile, release profile and `target/` moved to the root); `tools/dlc_kit/` (library, `f3dlc`, GUI); `tools/blender_export_f3course.py`.
- **Fixed:** `pack_custom_map.py` `load_glb` ignored glTF node transforms, so moved / rotated / scaled objects packed in the wrong place (map and course packs).
- **Verified on Linux:** `cargo test -p dlc_kit`; all installed packs validate; Test-in-game env recipe reaches a map and a course (headless); Blender export of a transformed road. **Not checked:** the GUI's look and dialogs by hand, Windows.
- **Seen:** the headless game segfaults inside NVIDIA's EGL library at exit (`SDL_VIDEODRIVER=offscreen`), after the screenshot.
- **Then:** the Rust mesh port (`src/mesh.rs`, `f3dlc import`, GUI Import mesh; no `build` pass-through any more) and the BGM track list. `.wpk` / `.wcl` are byte-identical to Python (`tests/python_parity.rs`).
- **Also fixed in `pack_custom_map.py`:** negative `.obj` face indices were off by one; the texture resize order is now pinned (Pillow 13 chose it by shape, so output depended on the Pillow version).
- **Next:** live track minimap, per-track sky / fog, saved replays.

### v1.3.4: sync with upstream Super3DX+ v1.2.4 + v1.3.0 (2026-12-20)
- **Method:** `git diff --binary 8172c69 <upstream main 6c9db1b> | git apply -3 --index` on `sync/upstream-1.3.0`, then 20 conflicted files resolved by hand. Fura fixes win on overlap.
- **Decisions (user):** versus select is upstream's three discs, NPC VERSUS moved to the Local Multi hub (`npc_flow` in `menu.h`); Switch gets a `switch-curl` backend in `src/http.c`; release is `v1.3.4` (DLC Kit moves to `v1.3.5`); crossplay with vanilla (`VS_BUILD` 180).
- **Merged by hand:** options file keys (Fura's first, then upstream's), screen ids (Fura keeps 56..60, upstream's follow), dual-socket host with upstream traversal on the main socket, sprite ids in `pack_fura_discs.py`, Fura's own address typing path removed in favour of upstream's join field.
- **Unchanged:** the junction drop fix (`link_branch_guard`).
- **Data:** upstream changed the core hash, so data is fully reconverted; `phys.img` and the binary must be rebuilt together.
- **Merge slips found by building and by screenshots:** `ghost_map()` body and the join-screen keyboard helpers were dropped, `extrapack.py` had a `car` name clash, and merged option rows overflowed (GAMEPLAY, Local Multi).
- **Verified on Linux:** builds (Linux, Switch, Android; Full and Lite), `server-py` tests, `ghost_store_test`, headless screenshots, NPC Versus and LAN races, a 3-player LAN race with one client killed (course without the Tonbori fork). **Not tested:** online host / browse between two game instances, the Tonbori junction drop, any hardware.
- **Ghost Battle stuck on NOW LOADING (upstream bug, reported by the user):** the title page waits for the ghost car's paint, but `load_wants_now()` never asked for it, so a painted rival hung until the long timeout. Fixed there (`src/app.c`). The upstream build shows the same hang with `MT3DX_GHOST_SEED=1` on Mesa/Intel.

### v1.3.3: DLC courses, Tier A routes + Tier B tracks (2026-12-19)
- **Scope (user's choice):** Tier A routes with a menu, Tier B tracks with a gate runtime + packer + original sample circuit. Tier B runs on the NATIVE custom-map physics with manifest gates, not on injected arcade road areas (`SAreaData` stays research). Blender course exporter, sky / fog / lighting, a live minimap, rivals and traffic on tracks: later.
- **Code:** `src/track.c/.h` (gate / lap / split logic, Lite stubs), `dlc.c/.h` (`track` gates, `course_ok` validation: the area must be in the named city), `menu.c` (`fr_kind` on `MENU_FREEROAM`, `DLC COURSES` pill above the TRAFFIC key on `MENU_COURSE`), `app.c` (`track_frame`, `track_hud_draw`, `dlc_times.txt`, Tier A arming over RESTART, `!dlc_tier_a` as `records_goal`'s keep flag). `track.c` added to `build.py`, `build_apk.py` and the Switch Makefile's Lite exclusions.
- **Packer:** `tools/pack_custom_course.py` (imports `pack_custom_map.py`).
- **User feedback round (same day):** Tier B did not stop at the finish (the arcade's clock was off, so no goal): `track_frame()` now forces `race.state = CAR_RACE_GOAL`, `over = 1`, and the stock finish flow runs with the stock result page (`track_result()`: a section row per lap); the leave path calls `freeroam_cleanup()`. Tier A read C1's records and name: it now has its own name (`hud_set_ta_name`, `menu_result.name`) and its own bests (`app_dlc_best_ms`, record boxes, result page, no ranking). Tier B's HUD is the arcade time attack's boxes with a lap / gate counter and a row per lap (`hud_set_track`). Added `docs/dev/BUTTON_MAP.md` (every key and button in use; linked from AGENTS.md and INPUT.md). New UI reference: `ui-reference/screenshots/47` to `51`, `docs/dev/UI_REFERENCE.md` section 8. Headless-verified on Linux: Tier B HUD, finish, result page; Tier A name box, record boxes, result page. Not verified: the sound stopping (log only) and the return to the menus after the page (leave path), Switch, Android.
- **Copyright clean-up:** every third-party game name was removed from tracked files (test map ids are now `big_map` / `big_map_all`). Git history and published tags still hold the old text.
- **Verified on Linux (headless):** `test/track_test.c`; Tier A launches and the route is applied; Tier B gates are crossed in the log. **Not tested:** Switch and Android, a full Tier B lap with a pad, Lite build on the device (see `docs/TESTING.md` section C).

### Switch: big DLC maps crashed on load (2026-12-19)
- **Cause:** commit `d70dd1e` (the white-texture fix) made every texture upload end with `DkBarrier_Full` plus an L2 flush and invalidate. A big test map uploads each mip level of thousands of textures, so one command list held thousands of full drains. The GPU hung until the system closed the game, with no deko3d error in the log. Before `d70dd1e` only 2048 textures fit (the rest white) and the barrier was cheap.
- **How it was found:** a debug build that uploaded one texture a frame and waited for the GPU after each never crashed. 156 textures in one frame did. The `d70dd1e` build crashed too. Memory, the dkgl limits and single bad textures were ruled out on the way.
- **Fix:** `upload_barrier()` in `platform/switch/dkgl.c` always defers to one barrier before the next draw, blit, mipmap or read-back (`OPTIMIZATION.md` R2, now always on; `lean_barriers.txt` only switches R1). Custom maps now stream in `FR_STEP_BYTES` (4 MB) a frame (`fr_stream_step` in `app.c`, `wpk_open` + `wpk_upload`); draws skip batches not uploaded yet, `bind_batch` skips pools without buffers, `warm_batches` waits for the stream, and `wpk_upload` unbinds the vertex array first.
- **Also fixed:** extra command-buffer blocks were destroyed while their frame could still be on the GPU; they now wait for that frame's fence (`cmd_retired`).
- **Debug aid kept:** an empty `synclog.txt` in the Switch save folder writes the log line by line (slow; keeps the last lines before a crash).
- **Verified on Switch by the user:** checklist D1-D3 passed (no crash, no white textures). The full big test map loads slowly. The Nagoya road in local multi is no longer blue; what is left looks like the sun's reflection, which the user accepts.

### Replay, gallery photos, QoL Batch 2, and the renumber (2026-12-19)
- **NPC Versus is a single-player mode now (user decision):** the replay also works there (`freecam_local_ok()`, seat 0). Seat 0's `car_state` already holds the other seats' cars in its `rival_*` fields, so `replay_record(&G.local_car[0])` records them as they are; `replay_car()` picks `G.local_car[0]` or `G.car`. Test hook: `MT3DX_REPLAY` also works in the local race. The manual checklist (step + expected output) is in `docs/TESTING.md` and every new feature adds to it (rule in `AGENTS.md`).
- **Renumber:** `v1.3.2` was never built, the last tag is `v1.3.1`. So `v1.3.2` is now Free Cam + Replay + gallery photos + QoL Batch 2, and `v1.3.3` is Tier A routes + Tier B tracks + Tier B polish. `v1.3.4` stays the DLC Kit. Comments, roadmap, `DLC_KIT.md` and handover were renumbered. Older log entries keep the numbers they were written with.
- **Replay (instant only):** `src/replay.c` records a frame every second arcade step (matrices as position + int16 quaternion, about 0.9 KB, the newest 10 minutes, a growing ring). Playback is the Free Cam in a replay mode (`freecam_begin_replay`; the timeline, `DRIVEN` and `TRACKSIDE` cameras, `FROM START`), with `replay_unpack` writing the scene into `G.car` each frame and the race's own `car_state` put back on leaving (`replay_saved`). A second pause pill (`menu_pause.replay`, `MENU_REPLAY`). `car_pose` and its blend moved to `src/pose.c` so both smooth motion and the replay use it.
- **Asked and decided:** instant + saved files + a browser was the first choice. Saved files need the race's setup (card, car, paint, aero, rivals, time zone, loaded packs) rebuilt from a file; `app.c` starts races from the menu state, so that is a snapshot job of its own. The user chose to ship instant replay now. The format and recorder are shaped for it (`docs/features/REPLAY_SYSTEM.md`, "Not built yet").
- **Gallery photos:** `capture.c` calls the weak `platform_gallery_photo`: Switch Album (`capssu`, fitted to 1280x720) in `main_switch.c`, Android MediaStore (`MainActivity.savePhoto`, API 29+) in `main_android.c`.
- **QoL:** `FPS + MS`, `SPEED UNIT` (`speedunit`), per-camera chase distance (`chasedist2`, `-1` = the option's default), `BACK UP SAVE` (`backup_save` in `app.c`), `REPLAY RECORDING` (`replayrec`). New option lines are appended at the end of the file, after `roamtraffic`, in the order they are read.
- **Verified here (Linux):** `test/replay_test.c` (rotation error 3e-5, blend, restart, ring); headless shots of the replay in `DRIVEN`, `TRACKSIDE` and `ORBIT` and of the pause menu with both pills after leaving; `MPH` on the plate; `BACK UP SAVE` run through the options screen on a copy of the save (9 files, `records/`); Linux Full + Lite, Switch Full + Lite, Android `--no-embed` build.
- **Not verified:** everything on Switch and Android hardware (replay, Album, gallery); the `FPS + MS` digits (the headless render garbles the top 48 pixels of a frame, so the counter could not be seen); the touch timeline; mph on the touch HUD; the `BACK UP SAVE` toast.
- The exit segfault of a headless race run is in the NVIDIA EGL driver (`libnvidia-eglcore`), with or without a replay.

### Free Cam: capture, music-only freeze, NPC Versus (2026-12-19)
- **Requests done:** sticks hidden with HIDE UI; shutter + record buttons (touch / `START` `SELECT` / `P` `R`), output in `<save>/captures/photos|videos`; frozen scene = music only; Free Cam in NPC Versus (`local_race_frame`, seat 0, `freecam_local_ok()`; `local_view_roof()` so the own car draws).
- **Capture:** `src/capture.c` reads pixels after the scene and before the controls; own PNG writer (zlib); video through an `ffmpeg` pipe (`-vf` needs quoting for the shell: it broke once on the parentheses), PNG folder without ffmpeg; recording is off on Switch / Android (`CAN_RECORD 0`; `popen` is stubbed there because libnx has none, so it still links). Pad AUTO moved to `LB`+`RB`.
- **Verified headless (Linux):** photo (1024x768 PNG), 5 s mp4, hidden UI shot, NPC Versus orbit + frozen shot. Linux Full + Lite, Switch Full + Lite, Android `--no-embed` build.
- **AUTO in NPC Versus:** `local_race_frame` drives seat 0 with `G.fc_ai` (`FC_AUTO_CPU`, gas eased) or `car_autopilot(1)` (`FC_AUTO_PILOT`); `freecam_local_enter` passes `allow_auto 1`. Headless shots show both moving the car; `MT3DX_FREECAM_AUTO` works in the NPC hook too.
- **Not verified:** everything on Switch / Android hardware; touch shutter and record; a recording on Windows (`_popen`); the NPC Versus pause pill and exit with a real pad.

### Free Cam adjustments after testing (2026-12-19)
- **Bugs fixed earlier:** held keys were `unsigned`, so opposite directions both went positive; the pause reopened with the pill focused, so CONTINUE re-entered the Free Cam.
- **Requests done:** UI in the `ui-reference/` list style (also now a rule in `AGENTS.md`); HIDE UI shows nothing, summoned by a side tap or a double tap (`tapped()` in `freecam.c`, `F.btn_t`); offered in every single-player mode, AUTO off on custom maps, story and 10-in-a-row; eased gas (`autop_gas` in `car.c`, `G.fc_gas` for CPU); CPU level pill (`cpu_diff`, `G.fc_ai_diff`), `ACE` by default; roadmap item "AI / CPU Driver Rework".
- **Not verified:** the touch summon (side tap, double tap), the gas feel by ear, story and 10-in-a-row with the Free Cam. Linux Full and Lite build, shots of the new style taken headless.

### Free Cam and the DLC Kit decision (2026-12-19)
- **Request:** a free camera opened from the pause menu (frozen scene at first, a freeze / run toggle, drone-style two-stick controls, orbit, orbit + drone combined for watching an auto drive, Android too), for `v1.3.3`. Plus: decide whether a DLC editor or only DLC tools is right (it should handle `.wpk`), for PC, and pick the language. Put both on the roadmap.
- **Free Cam (built):** `src/freecam.c` / `freecam.h` (Full only; Lite gets header stubs and `freecam.c` is out of the Lite source lists in `build.py`, `build_apk.py` and the Switch `Makefile`).
  - Modes `DRONE` / `ORBIT` / `FOLLOW`, SCENE frozen or moving, AUTO `OFF` / `PILOT` (`car_autopilot`) / `CPU` (`ai_step` through the new shared `ai_drive()` on `G.fc_ai`).
  - Entry: a pill under the pause discs (`menu_pause.free_cam` / `.pill` / `.to_cam`, `MENU_FREECAM`). Down from the discs or a tap chooses it.
  - Freeze is `steps = 0` plus no pose blend. The car input is zeroed while it is up, and `app_racing()` is false so race keys do nothing.
  - The camera is written by `freecam_apply()` after the pose blend and before `draw_backmirror`, so follow and orbit use the blended car and do not jitter.
  - The HUD is replaced by `freecam_draw()`. Pad buttons arrive in `app_input`, touches in `app_touch`, and the SDL frontend adds events 16 / 17 / 18 (keys, right-drag look, wheel).
  - `app_back_key` leaves it (Android back).
  - `G.console` is true on desktop too, so the first hint set comes from `menu.ctl_touch` (opened by a tap), `menu.pad_only`, else keyboard. It follows the last input afterwards.
- **DLC tools decision (docs only):** tools first, not a full editor, in Rust, as `tools/dlc_kit/` (`v1.3.4`). Reasons and the CLI / GUI shape are in `docs/features/DLC_KIT.md`.
- **Verified here:**
  - Linux Full and Lite build; Lite has no `freecam` code symbols (only the three `app_freecam_*` stub wrappers).
  - Headless 1024x768 shots (Open Roam, C1) of drone, orbit, follow, AUTO PILOT, AUTO CPU (the car moved and follow rode with it), hidden UI, keyboard hints, touch hints and the pause pill.
  - `build.py switch` and `build.py android --no-embed` compile.
  - A headless run with `MT3DX_AUTOQUIT` segfaults at exit with or without this change (pre-existing, offscreen driver).
- **Not verified:** Switch and Android runtime (pad, touch sticks, back key), keyboard / mouse input by hand (only the code path and hooks were exercised), AUTO PILOT / CPU on other courses, behaviour when the race ends while the scene runs (closes itself, by code reading only).
- **Docs:** `CAMERA_MODES.md` §5, `DLC_KIT.md` (new), `ROADMAP.md` (Free Cam row and bullet, `v1.3.4` DLC Kit, Phase 6 trimmed), `CHANGELOG_FURA.md`, `TESTING.md` (`MT3DX_FREECAM`), README / AGENTS / docs index links.

### Agent instruction-file audit (2026-12-19)
- **Request:** a prompt audit of the Claude Code config (`CLAUDE.md` + imports, `~/.claude` skills), then apply every fix, `GEMINI.md` included.
- **Session log moved:** it now lives here, word for word (it was `HANDOVER.md` lines 21-131). `HANDOVER.md` keeps the snapshot, invariants, open items and handy commands, so less loads into every session. The handover rule in `AGENTS.md`, `CLAUDE.md` and `GEMINI.md` now says: update `HANDOVER.md`'s invariants / open items, and add the entry here.
- **Stale facts fixed:**
  - `HANDOVER.md` handy command `build.py switch --edition lite` → `--lite`. `build.py` has no `--edition`; only `setup.py` does. `AGENTS.md` and `HANDOVER.md` now say which script takes which flag.
  - "all 56 menus" → 61 `MENU_*` screens (`AGENTS.md`, `GEMINI.md`, `docs/dev/UI_REFERENCE.md`, `ui-reference/README.md`). `ui-reference/catalog/menu_screens.json` still lists only 56 (see Open items).
- **Verified:** paths and flags checked against `build.py`, `setup.py` and `src/menu.h`; the moved log was diffed against the original. Docs only, no build needed.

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
- **Bug** (user video, big test map jump ramps, NATIVE):
  - The car pitched up to 65°, stalled in mid-air, then drove on rolled over.
  - Cause: the wheels followed the ground independently. The test map's ramps have no real side walls, so one wheel rode the ramp's side edge 4.8 m up while the other three stayed down. The arcade's `CTouch` got an impossible plane.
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
  - Wall, corner, kerb, median, stairs, ledge, ramp and hill tests (see doc §1a), plus a big imported city test map.
  - The GAMEPLAY row, and the `cmapphys` save key.
  - Builds: Full and Lite Linux, Switch Full/Lite `.nro` (Full `phys_rc.o` references `rc_on_override`, Lite has no `cmapphys`), Android arm64 Full/Lite and armv7 Full.
- **Not tested:** Switch and Android runtime, pad or wheel feel, the other big test-map regions.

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
- **Switch white textures (big maps / intermittent white UI)** — `dkgl.c`: `MAX_TEX` 2048→16384 (the big test map has ~6k textures; overflow fell back to the white texture), buffers/VAOs/free-lists/img slabs raised; full barriers + L2/descriptor invalidation after every copy/blit/mipmap; sampler descriptors deduplicated (256 slots, indexed by `samp_id`); deleted texture IDs are retired for a frame (`alive = 2`, released in `drain_defer_slot`) so a reused ID can never overwrite a descriptor the GPU is still reading; `glGetIntegerv` now answers `GL_CURRENT_PROGRAM`, blend/depth state (HUD `el_apply` read `GL_CURRENT_PROGRAM` = 0 on deko3d, which could drop the program after `el_end()` → missing HUD pieces such as route-sign indicator). **Not hardware-tested yet** — ask the user to verify on a Switch.
- **Indicator missing but sound plays** — same root cause (`glGetIntegerv(GL_CURRENT_PROGRAM)` returned 0 on deko3d so the HUD restored program 0 after `el_apply`); plus on custom free-roam maps the phantom C1 turn-sign chimes are now muted (`app.c`, `!G.fr_custom_map`).
- **Play-hub 3 discs text-only on release builds** — art now embedded in the binary (`src/fura_discs_bin.h`, loaded by `anm.c` `extra_load` for any id missing from `menu_extra.bin`; skipped for Lite). `tools/extrapack.py` already bakes the same art for fresh data builds.
- Added this `HANDOVER.md` + rule in `AGENTS.md` / `GEMINI.md`.

### Earlier (see git log / `CHANGELOG_FURA.md`)
- Lite edition, Rust setup GUI, Switch deko3d touch + full touch audit, v1.3.0 release zips (private data zip stays local).
