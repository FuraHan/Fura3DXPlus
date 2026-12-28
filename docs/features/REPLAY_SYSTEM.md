# Replay (`v1.3.2`, Full edition only)

**Status: Implemented & Verified on Linux (headless screenshots, `test/replay_test.c`). Switch and Android build; their runtime is not hardware-tested.**
Saved `.f3rep` files and a replay browser are **Theoretical / Planned** (see "Not built yet").

A single-player race (and an NPC Versus race with one human, seat 0 of `G.local_car`) is recorded as it is driven. From the pause menu, the **REPLAY** pill (beside FREE CAM) opens the recording over the held scene: play / pause, `0.5×` `1×` `2×`, a scrubbable timeline, and a choice of cameras. Leaving returns to the pause menu with the race exactly as it was.

## What is recorded

`src/replay.c` keeps one frame every second arcade step (30 a second) while a race of one's own runs (`G.menu.replay_on`, `OPTION > GAMEPLAY > REPLAY RECORDING`, on by default). A frame holds every matrix the picture draws as a position and a rotation quaternion (20 bytes instead of 64): the player's car and tyres, the three rivals, up to 12 traffic cars and 6 oncoming cars, and the driven camera. It adds the tyre turns, the brake and headlight bits, the camera's field of view, and which cars are on. About 0.9 KB a frame, so the **newest 10 minutes** (`REPLAY_MAX_S`) cost about 16 MB. The buffer grows as the race goes on and is a ring once full.

Not recorded: the HUD, sound, sparks, smoke, tyre marks and the speed camera flashes. The HUD is not drawn during a replay, the sound is music only (as in a frozen Free Cam scene), and the effect managers have nothing to emit from (`car_state.effect` is cleared).

A new race clears the recording by itself: `replay_record` sees the countdown go back up or the race clock go back. Not recorded at all: the lab (its scaled cars), versus, local multi-player, movies, and a paused or finished race.

## Playback is the Free Cam in replay mode

The replay is not a second camera system. `freecam_begin_replay()` opens the Free Cam with `F.replay` set, and the app unpacks `freecam_replay_t()` into `G.car` after each `freecam_step()`. Everything the Free Cam already does (pad, keyboard, mouse and touch input, the buttons, `HIDE UI`, the photo and record buttons, the held scene: `freecam_frozen()` is always 1 in a replay) applies as it is.

Changes in replay mode (`src/freecam.c`):

- It starts with `DRIVEN` (the recorded camera). All the Free Cam's cameras are there ([`CAMERA_MODES.md`](CAMERA_MODES.md) §5). `DIRECTOR` and `SHOWCASE` give the same shot for the same moment each time, and a `PATH` point belongs to the moment it was put at (a mark on the timeline).
- On the left `REPLAY` (`PLAYING` / `PAUSED`), `REPLAY SPEED` (`0.5X` / `1X` / `2X`) and `START`. The timeline (tap or drag) is above the bottom buttons. `MOVE SPEED` is in SETTINGS.
- Pad: `A` play / pause, D-pad left / right scrub (8 s a second), D-pad up / down the speed, from the start in SETTINGS (`LB` + `RB`). Keyboard: `Space`, `[` `]`, `G`, `Home`.
- At the end it pauses; `PLAYING` there starts again.

## Files and symbols

- `src/replay.c`, `replay.h`: `replay_record`, `replay_reset`, `replay_length`, `replay_unpack`. Lite gets inline stubs in the header, and the file is out of the Lite lists (`build.py`, `platform/switch/Makefile`, `platform/android/build_apk.py`).
- `src/pose.c`, `pose.h`: the `car_pose` blend (`pose_get`, `pose_set`, `pose_blend`) that smooth motion already used, moved out of `app.c` so the replay shares it. Built in both editions.
- `src/freecam.c`: the replay mode (`F.replay`, `freecam_begin_replay`, `freecam_replay_t`, `freecam_replay_active`, `freecam_replay_seek`).
- `src/app.c`: `replay_available` / `replay_enter`, the saved `car_state` (`replay_saved`, put back in `freecam_leave`), the `replay_record` call after each step, the `MENU_REPLAY` branch.
- `src/menu.c` / `menu.h`: the second pill (`menu_pause.replay`, `.pill` 1 or 2, `.to_cam`), `MENU_REPLAY`, the `REPLAY RECORDING` row.
- Options file: `replayrec <0|1>`.

## Verify

```bash
cc -O1 -DRC_FPT=double -Isrc test/replay_test.c src/replay.c src/pose.c -lm -o /tmp/replay_test && /tmp/replay_test   # pack / unpack, blend, restart, ring
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=60 MT3DX_FR_MAP=0 MT3DX_AUTODRIVE=1 MT3DX_REPLAY=220:4:2 MT3DX_SHOT=28 \
  MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=30 build/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1280x720
```

`MT3DX_REPLAY=<frame>[:camera[:seconds]]` opens the replay at a race's frame (camera: the numbers in [`TESTING.md`](../TESTING.md)), paused at that second; `MT3DX_REPLAY_LEAVE=<n>` leaves it n frames later. Use a copy of `output/save/`.

## Not built yet (Theoretical / Planned)

- **Saved `.f3rep` files and an `OPTION > REPLAYS` browser.** The recorder's frames are already a flat, versionable struct, and a file would be that struct under zlib. What is missing is the race's setup: starting a race (`app.c`) reads the card, garage car, paint, aero, wheels, rivals, time zone and loaded packs from the menu state, so a file would have to carry and rebuild all of it. Do this with a setup snapshot, not by replaying through the menus.
- The eight chase cameras inside a replay (they are built from live physics in `car.c`).
- Engine sound, sparks, smoke, tyre marks and the HUD in a replay.
- A replay after the goal: the REPLAY pill is only on the pause menu during the race, which stops being recorded once it has finished.
