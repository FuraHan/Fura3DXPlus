# PS3 and PSP ports: working notes

What they are and how to build one from a fresh clone: [`docs/platforms/PS3_PSP.md`](../docs/platforms/PS3_PSP.md). This file: tools, measurements, what went wrong and why.
Only the ports' own sources here are in git (`.gitignore` names them). Everything else in this folder is local: game data, builds, throwaway work.

## Game ports (2026-12-22)
Micro (the whole Lite code, `-DFURA_LITE`) on both consoles, Mini (Full's code, `ED=mini`) on PS3 only. The numbers here are from the emulators; a real PSP is far slower (Real hardware).

| | PS3 (RPCS3) | PSP (PPSSPP, 64 MB) |
|---|---|---|
| textures | full size, DXT | all data from Mini's copy (no buildings, night = the day map under the night sky), sides up to 256; menu pictures half size |
| courses, modes | all five cities, every mode | the same (Micro only) |
| race frame | 16.7 to 17 ms (60 fps) | 17 to 34 ms, up to 49 ms in the heaviest places (table below) |
| memory free in a race | 28 MB or more main (Mini: 19 MB in NPC Versus) | 1.1 MB at the least (kept free by dropping far map pieces) |
| physics | same result line as Linux | same result line as Linux |

Build (needs `~/ps3dev`, `~/pspdev`): `common/sync.sh ps3|psp` copies `src/` and applies `<console>/patches/`; `python3 common/consoledata.py ps3|psp` converts the data; `make -s -j12 C=ps3|psp`; `make C=ps3 [ED=mini] pkg` packs `ps3/build[-mini]/FURA3DX00.pkg` / `FURA3DX01.pkg` (2.4 GB, arcade data: not to be shared; the tool needs 4 GB of memory and about 6 minutes, silent).
After an edit in `<console>/build/src`: `common/mkpatch.sh <console>`, or the next sync loses it.
Test: `common/run.sh`, `common/race.sh`, `common/cities.sh` (saves are copies). They leave an `env.txt` beside the game that plays by itself: delete it before playing by hand.
PS3 editions: `make C=ps3 [ED=mini]` builds in `ps3/build` / `ps3/build-mini`; `install` puts it into the user's own RPCS3 (`FURA3DX00` Micro, `FURA3DX01` Mini; keeps the save there), `pkg` makes the package.
`common/modes.sh OUTDIR ED:MODE...`: every mode by script (list at the top of its `case`), one result line and the pictures each; `JOB=2`, `JOB=3` run beside it in their own RPCS3 homes. The first run of a new build needs `LOAD=100` (RPCS3 compiles for up to 80 s), else it says NOT ENDED.
`make C=ps3 [ED=mini] iso` makes the game as a disc (`ps3/build[-mini]/Fura3DXPlus Micro.iso` / `Mini.iso`, 2.5 GB) with `makeps3iso` (ps3iso-utils, `~/ps3dev/bin`). For a console with custom firmware or HEN: the `PS3ISO` folder of webMAN MOD or multiMAN. `ISO=1 common/run.sh` boots it in RPCS3. `zip` instead of `iso` also packs it with `ps3/BACA_DULU.txt`, the testers' readme in Indonesian.
From a disc (`/dev_bdvd`, read-only) the save, log and photos go to `dev_hdd0/game/FURA3DX0xSAVE` (`sysGameDataCheck` and friends, `plat_ps3.c`), apart from the PKG version's save.
`make C=psp zip` makes `psp/build/Fura3DXPlus Micro.zip`, the folder `PSP/GAME/Fura3DXPlus` for a real PSP. `make C=psp iso` makes `psp/build/Fura3DXPlus Micro.iso` (1 GB, needs xorriso) for PPSSPP. Its saves: `ms0:/Fura3DXPlus`, apart from the `EBOOT.PBP` version's. `ISO=1 common/run.sh psp` boots it.
`pkg` and `iso` run `tools/leftovers.py` first: a save, log, `env.txt` or home path in the data stops them.
PSP extras: `PROF=1` (time per part, and the parts of the longest frame), `MEMTRACE=1` (heap by caller); `rm psp/build/main.o` when switching.
`psp/speed.sh NAME=EBOOT.PBP...`: `PROF=1` builds in the same race side by side, at `CLOCK=111` (`COURSE=n`). `make C=psp B=psp/build-sample PROF=1 SAMPLE=1` and `psp/sample.py LOG ELF [BLOCK]`: time per function. `psp/rctest.sh`: the rewritten physics against the plain ones on the PC, 24 cars; run it after any change to `psp/rcfast.*`.

PS3, every mode (RPCS3; frame ms = fastest and slowest five-second average, loading hitches included; all ended, no `rc:` or memory error):

| mode | Micro | Mini | main memory free |
|---|---|---|---|
| Time Attack, five cities, day and night | to 24.4 ms | to 23.2 ms | 28 MB or more |
| Story won / lost, Ghost, 10 outrun | to 24.6 ms | to 22.5 ms | |
| Local Multi 2 / 3 / 4 | | 16.6 to 24.0 ms | 37.7 / 29.7 / 37.7 MB |
| four CPU cars to the results | | 16.6 to 24.0 ms | 37.7 MB |
| NPC Versus | | to 21.5 ms | 19.6 MB |
| Free Roam, Replay / Free Cam with a photo | | to 19 / 26.5 ms | 29 MB |

Added 2026-12-23 (`modes.sh` modes `free`, `openroam`, `freeback`; Mini on PS3, Micro on PSP; no `rc:` or memory error):

| mode | PS3 frame ms, main memory free | PSP memory free |
|---|---|---|
| Free Drive | 16.7 to 20.7, 27.7 MB | 12.5 MB |
| Open Roam | 16.6 to 28.3, 27.7 MB | (Micro has none) |
| Free Drive left, then a story race: its own distance, not 999 km | yes | yes, 3.6 MB |
| NPC Versus, rerun | 17.7 to 35.8 (another emulator beside it), 19.4 MB | |

Free Drive and Open Roam host a one-player versus game over UDP, and neither console build has a network. `common/loopsock.c` is that UDP in memory, under the real `net.c` / `vs_host.c` (self-test: `-DLOOPSOCK_TEST`). LAN and online stay off (`net_has_network()` is 0).

PS3 notes:
- `gen/` swaps bytes in everything that crosses into arcade memory; the link packets, recorded runs and the title log too (without it split-screen cars never started).
- `rename()` refuses to replace a file on both consoles: `__wrap_rename` in `common/main.c` removes the target first. Before it, only the first save was ever written.
- Split-screen loads Mini's maps from `ps3/data/split/`; its map buffers go to video memory and the 64 MB pool holds the extra physics blocks (8.5 MB a player; `glc_split`, `rc_block` in `ps3/rsxgl.c`).
- A cube map's six faces sit 128 bytes aligned, one after the other; a cube with faces of two sizes must read black, as in GL.
- `MT3DX_AUTOPILOT` needs `-DWMMT_EGL` on `car.o` (the Makefile has it).
- LAN / online: the lobby opens and leaves cleanly, nothing behind it was tried. No DLC maps, no videos.

PSP, flat out (`WMMT_PILOT=1`), five-second averages in PPSSPP; all ended, no `rc:` or memory error:

| mode | frame ms | least memory free |
|---|---|---|
| Tokyo C1, whole course to the result | 16.7 to 48.8, mostly 17 to 30 | 1.4 MB |
| Tokyo Wangan (`fast5`), 4 minutes, night | 32 to 44, mostly 33.5 | 2.9 MB |
| Osaka, 4.5 minutes | 16.7 to 44.8 | 12.4 MB |
| Nagoya, whole course to the result | 16.7 to 38.5 | 9.6 MB |
| Fukuoka / Hakone, first minute | 16.9 to 31.4 / 19.5 to 33.5 | 13.6 / 11.1 MB |
| Story, won and lost | 17 to 42 | 4.1 MB |
| 10 outrun, level 1, all ten rivals to STAGE CLEAR | 18.7 to 37.6 | 1.3 MB |
| Ghost Battle, whole race, result, menu | 17 to 45.8, mostly 33.5 | 1.1 MB |

PSP notes:
- **Shaking world, road edges torn or sunk (fixed 2026-12-23):** the GE keeps 16 bits of a number and got whole map places (up to 186000 units: steps of 2 to 4, 20 to 40 cm), rounded anew for every batch and frame. Now `from()` in `gugl.c` sums them on the CPU and the GE gets what is left. Worst error 10 m ahead: 19.5 to 0.08 pixels. The depth's offset is one value a camera (`matrices`), else each batch had its own depth.
- **Soft edges were missing:** the fringe pass (`c.a >= uAlphaRef) discard`) was taken for a cutout and drew the wrong half: lane lines in dots, no soft shadows.
- **Painted lines and signs** lie 0.1 above the road: pulled to the eye like the shadows (`TEX_DECAL`, 1 percent on PSP), and blended, not cut (`glc_soft`).
- **Swimming textures:** Tokyo's texture places reach 478 repeats, 2 texels a step in 16 bits; `uv_near` in `consoledata.py` moves each surface by whole repeats.
- **Pace:** a scene a little over 1/60 s came at 60 and 30 in turns. `glc_present` holds 1/30 there and goes back when there is room. `uneven N of M` in the log counts the changes (53 of 208 before, 2 of 149 after, at one place).
- **Silence** came from the tests, not the game: PPSSPP counts its copies in `/dev/shm/PPSSPP_ID` and mutes all but the first; a killed one stays counted. `run.sh` now runs in `psp/home$JOB` with a `/dev/shm` of its own. If it is ever silent again: close every PPSSPP and delete that file.
- **Black picture** from about 250 km/h: the speed blur drew the 3D view into an off-screen picture, which `gugl.c` has not. Blur is off (`render_blur_begin`).
- **Boards and walls across the road (fixed 2026-12-25):** `wpk_pack` stores a place as -32767 to 32767 around its piece's middle. Far from the map's centre that middle is rounded, so the outermost place could come to 32768, which is -32768: the piece's other side. 1114 pieces had a corner there, 81 of Tokyo's 248 arrow boards among them (Yokohane, 14.6 and 14.7 km to go). The reach is now measured from the rounded middle.
- **PPSSPP forgives, a PSP does not:** each thread starts with floating point traps on (`plat_fpu()` first in every new one) and needs `PSP_THREAD_ATTR_VFPU` for the vector unit; places must be even for `lw` and on 16 for `lv.q`; what the GE or the other processor reads or writes needs the cache written back or dropped, in whole lines of 64. The physics were run on the PC with `-fsanitize=alignment`: no odd place in 24 cars.
- Physics and all maths are single precision (`FPT`, `pspshim.h`): the FPU has no doubles. The 900-frame probe line is the same as with doubles.
- `anm_sprite` searched every sprite by id, 100 times a frame: 10 to 16 ms of HUD in a race with a rival. The patched `anm.c` remembers the answers. The shared `src/anm.c` still searches.
- Memory: far map pieces go when under 1.5 MB is free (`STREAM_LEFT`), car and map textures over 128 a side come at half size when under 10 MB is (`glc_spare`), menu pictures go after half a second unused when under 4 MB is (`anm_trim`), a texture without smaller copies gets no room for them (`be_tex_alloc`), 10 outrun keeps two rivals' cars (`ten_far`), the physics heap is 1.5 MB (a ghost battle needs 1.1 as it ends; one buffer grows with the course).
- Tools: `common/sweep.sh psp|pc` (pictures at places along a course), `modes.sh` with `C=psp` (`fastN` = course N flat out, `z=` in front: at night; `tenfast`), `run.sh` with `HEAR=1` (records what the emulator plays: `heard.raw`).
- City maps are read a chunk at a time from the open file (`chunk_in` in the patched `render.c`), 8 MB at most (`STREAM_MAX`), the furthest out of reach go first. The bound vertex array must be 0 while loading, or it takes the new index buffer.
- The GE drops a triangle with a corner outside its 4096 pixels: `guard()` in `gugl.c` cuts those at the edge on the CPU. It tests a ball around every 16 triangles (`glc_part`, after a batch's vertices), not each triangle: that took 9 to 15 ms a frame.
- **No indices (2026-12-25):** a real GE takes about 5 M indexed vertices a second from memory and 20 M or more in a row ([PSPBench](https://github.com/SandstoneDev/PSPBench), a PSP-3000). Maps and cars are now drawn in a row: `consoledata.py` puts a batch in strips where that is shorter (bit 31 of `idx_count`; cars 1.56 corners a triangle, maps 2.5 to 2.95), `batches_up` writes the corners out in order. An older program cannot read this data. A strip lies in the file where its list was: at the file's end it cost a jump a batch, and the ISO's race loaded 25 s later. PPSSPP cannot show the gain; its drawing time (CPU) went from 10.8 to 6.5 ms at one place in Tokyo and from about 25 to 10 at another. Pictures compared in all five cities. Least memory with `REAL=1`: Ghost Battle 1.1 to 1.8 MB, 10 outrun 2.7, Story 2.2, Tokyo flat out 2.4, night 3.5.
- **Fades and see-through menu parts were solid (fixed 2026-12-25):** the GE ignores its ambient colour when a corner has its own, so every sprite's alpha was lost (a black pause screen), and plain areas (`uColor`, no texture) were not drawn at all. `gather()` now puts the factor into the corners. The cost is the pixels of the filled areas, only while they show.
- **Speed test on a console:** `PROF=1` build, `ge wait` in the log (the CPU's wait for the GE: high = the GE is the limit, 0 = the CPU is), `SAVE=<folder>` in `env.txt` for a save of the test's own.
- No render targets: blur, mirror, wet road and real reflections are off. Stage effects, the course miniatures and the aura are left out of the data.

**As on a console, `REAL=1` before `common/run.sh` or `modes.sh` (2026-12-24):** run it before every release.
- PS3 (`ps3/rpcs3.sh`): disc and disk at the console's speed, its order of commands, strict drawing and maths; `SD=1` too: 720 x 480, 4:3. The memory was always the console's (213 MB).
- PSP: a Go's 51 MB, a disc's speed for the ISO; `CLOCK=222` for a slower processor, `SOFT=1` for PPSSPP's exact drawing (menus only: a race takes too long to load).
- Not to be had: the PS3 processor's speed, and a GPU that works on while the game does. **The `v1.4.1` PS3 program, whose textures were wrong on a console, draws right with `REAL=1` as well.**

| `REAL=1` | race frame ms (five-second averages) | least memory free |
|---|---|---|
| PS3 Micro ISO, Time Attack | 16.7 to 23.4 | 31.5 MB |
| PS3 Micro, Story to the result; Time Attack with `SD=1` | 16.6 to 51.6; 16.7 to 32.6 | 31.5 MB |
| PS3 Mini ISO, NPC Versus / Local Multi 4 | 16.7 to 17.6 / 16.7 to 20.5, after one stop of 25 / 20 s to load | 19.3 / 37.4 MB |
| PS3 Mini ISO, Open Roam | 16.8 to 50.0 | 28.7 MB |
| PSP, Ghost Battle / Tokyo flat out | 30.9 to 34.4 / 16.9 to 34.2 | 1.4 / 4.0 MB |
| the same, `CLOCK=222` | 33.3 to 52.1 / 33.7 to 49.1 | 1.5 / 3.9 MB |

Start from the disc: PS3 5.9 to 9.9 s, PSP ISO 10.4 s (2.1 s before).

Real hardware (the emulators draw in step, so neither bug can show there; testers' videos go in `hwtests/`, local only):
- **PS3, v1.4.1, 2026-12-24:** road and walls wore another draw's texture, other ones every frame; HUD, cars and places right. A real RSX lets a new texture overtake the draws before it. In a race about 265 draws a frame change only the texture, all by `rsxDrawIndexArray`, which sends the pipeline one invalidate; the HUD's go by `rsxDrawVertexArray`, which sends three. `rsxgl.c` now sends the rest before every indexed draw, and flushes the texture cache with each new texture (Mesa's nv30 driver does both). **Not yet seen fixed on a console.** If a tester says it is slower but right, try without the texture flush first.
- **PS3 on an old 4:3 television (the same video):** the television hides the picture's edges, and the HUD at the left and right is cut. Nothing in the game keeps clear of them yet.
- **PSP Go, v1.4.1 ISO, 2026-12-24:** menus of white boxes (arrows, buttons and a few pictures right), a crash as the race loads. Not enough memory: `texture()` draws a picture that got none in plain white. Custom firmware heeds `MEMSIZE=1` for a folder's EBOOT.PBP only (ARK-4 `loadSettings`: apitype 0x141, 0x152), never for an ISO. The same picture and crash in PPSSPP with 20 of its 56 MB held back; with 24 MB in all it does not get past loading. Now: the folder version (`make C=psp zip`), a message at the start under 30 MB free (`check_memory`), saves on `ef0:` where there is no `ms0:`. Seen fixed on the same Go: 33.9 MB free at the start, every menu picture right.
- **PSP Go, folder version, 2026-12-24:** the car select stayed at `NOW LOADING`. It waited for all of the maker's cars (12 Nissans), and its frame, 45 to 59 ms on the console, was past any loading budget, so the loader did one small step a frame. In PPSSPP with `CLOCK=60` (the console's menu frame times): 45 s to the first car, then 12 fps; now about 3 s. The PSP shows the car in front and the one on each side (`ring_near`), waits for the front one only, lets left and right pass meanwhile, and loads 80 ms a waiting frame, 16 ms in the others (`load_step`). A tap shorter than a frame counts (`plat_pad`). **Not yet seen fixed on a console.** `CLOCK=60` is the setting for menus; for races `CLOCK=222`.
- **PSP, races, 2026-12-25 (the user's test):** about 5 to 10 fps in 10 outrun, 10 to 15 fps in Time Attack. PPSSPP says 30 to 60: it does not show the console's speed. Marked done for now; for more speed, measure on the console first (`PROF=1`).
- **PSP Go, first log with `ge wait`, 2026-12-25 (Time Attack by hand, Tokyo, 70 s, normal build):** no error, 5.7 MB free at the least. 82 to 118 ms a frame, 10.6 fps on average; `cpu` 67 to 104 ms, `ge wait` 2 to 5: the CPU is the limit, not the GE, so palette textures would not help.
  - Each frame runs 5 to 6 physics steps to keep the clock, so every ms saved elsewhere also saves physics. How the CPU's time divides is not known yet: it needs the `PROF=1` build.
  - Some 10 ms a frame go to waiting for the screen's next refresh (`glc_present`; `frame` less `cpu` less `ge wait`). A third picture buffer would fit in the 2 MB of video memory by the sums (1.95 MB with the depth).
  - Stops of 0.4 to 0.75 s come in the same five seconds as new map pieces (`buf` grows): `chunk_in` reads while the game waits, as its `shortcut:` comment warns. One stop of 0.57 s came without a growing `buf`.
  - Menus: 50 to 65 ms of drawing for about 150 draws, `ge wait` 0.1 to 0.2. Another 7 ms a frame lie outside the menu's own timer, probably the `slow menu frame` line written to storage every frame.
- **PSP, third round, 2026-12-25 (after that log; not on a console yet).** With `CLOCK=111` PPSSPP gives the old program the frame times of that log, so it stands in for the console. It does not model the cache, so take the numbers as an estimate.
  - Tokyo, course 0, from 125 to 33.6 ms a frame, the longest from 634 to about 70. The game holds 1/30 s when 1/60 is out of reach.
  - Time Attack from 25 to 70 s, ms a frame: courses 0, 2, 7, 10: 33.5 to 33.6 (`cpu` 26 to 27). Wangan (4) 36.2 and Yokohane (6) 35.8, with stretches of 38 to 39: about 26 frames a second there. The rest is spread thin: a third less draw distance saves 1 ms.
  - What it took: the arcade's memory as one array at a fixed place (`rcfast.py` rewrites the physics for it), music as MP3 on the Media Engine (Ogg again by itself if that fails, `BGM_OGG=1` to force it), sounds mixed in whole numbers, `guard()` and matrices on the vector unit, only changed state sent to the GE, pieces out of view dropped before anything is set for them, three picture buffers (`glc_present`), no `slow menu frame` lines.
  - Map pieces are read by a thread (`job_thread` in the patched `render.c`), 1 ms of work in 5. A piece not there yet is left out unless it is within 60 m. `log.txt` counts both (`map pieces in view not there yet`, `waited for`): 0 to 6 in a race.
  - The data has the songs twice, MP3 and Ogg: 117 MB more.
- **Memory on a real PSP:** at most 51 MB on a Go (ARK-4 `patch_partitions`), PPSSPP gives 56. Measure with `REAL=1`. A Ghost Battle then lacked 10 textures; map and car textures now come at half size from 8 MB free on (was 4): none lacks, Tokyo keeps 4 MB free (was 1.6) and looks the same.
- **PSP, found by reading:** textures and buffers were freed and written while the GE could still read them, 3 to 11 times in 300 frames of a race. `settle()` in `gugl.c` waits first. PSPSDK flushes the texture cache with every `sceGuTexImage`, so the PS3's bug is not there.

Not tested: real hardware beyond the above (the PS3 code uses no tiled memory or Z-cull, so its speed there is unknown), a pad by hand, RPCS3's own `.pkg` installer (the package was unpacked with the SDK tool, compared file by file and booted), Local Multi with real pads, LAN and online, PS3 blur and mirror.
