# PlayStation 3 and PSP ports

**Status:** experimental (`v1.4.1`). Every mode was run by script in the RPCS3 and PPSSPP emulators. On a real PS3 `v1.4.1` starts and races, but the road and walls flicker between wrong textures; a fix is in the source, not yet confirmed on a console. On a real PSP it races, at about 5 to 10 fps in 10 outrun and 10 to 15 fps in Time Attack (2026-12-25). Use the folder version (Install): the `v1.4.1` ISO got too little memory from the firmware, with white boxes in the menus and a crash at the race. The source since is about three times as fast by estimate (about 30 fps on most courses), not yet run on a console.

| | PS3 | PSP |
|---|---|---|
| Editions | Micro (Lite's features), Mini (Full's: Local Multi, NPC Versus, Free Roam) | Micro |
| Needs | custom firmware or HEN | custom firmware and 64 MB of memory (PSP-2000 or later) |
| Race speed in the emulator | 60 fps | 30 to 60 fps |
| Race speed on a console | not measured | 5 to 15 fps |
| Size with data | 2.5 GB | 0.9 GB |
| Not there | LAN and online, DLC maps, videos, blur, mirror | the same, and city buildings, wet road, night maps |

## Build
Linux only. You need your own converted data (`output/data/` and Mini's copy from `tools/mini.py`), `gcc`, `rsync`, and:
- **PS3:** [ps3toolchain](https://github.com/ps3dev/ps3toolchain) with PSL1GHT in `~/ps3dev` (PPU compiler, `rsx-cgc`, `fself`, `sfo`, `pkg`), and `makeps3iso` from [ps3iso-utils](https://github.com/bucanero/ps3iso-utils) in `~/ps3dev/bin`.
- **PSP:** [pspdev](https://github.com/pspdev/pspdev) in `~/pspdev`, and `xorriso`.

**Setup GUI:** pick MINI or MICRO, tick PlayStation 3 or PSP, press build. The same from a terminal:
```bash
python3 setup.py --mode build --edition micro --platforms ps3,psp   # output/lite/ps3/, output/lite/psp/
python3 setup.py --mode build --edition mini --platforms ps3        # output/ps3/
```
The first PS3 build of each edition takes over 5 minutes (the physics code is one big file).

By hand:
```bash
cd experimental
common/sync.sh ps3 && python3 ps3/mkpatched.py      # src/ with the port's patch; the physics code for a big-endian processor
python3 common/consoledata.py ps3                   # the data
make -s -j8 C=ps3 && make C=ps3 iso                 # Micro
make -s -j8 C=ps3 ED=mini && make C=ps3 ED=mini iso

common/sync.sh psp && python3 common/consoledata.py psp
make -s -j8 C=psp && make C=psp zip iso             # the folder for a real PSP, the ISO for PPSSPP
```
The program and its data must come from the same version, or the game says `menu.bin is damaged`.

**The ISO, PKG and data hold the arcade game's own files: they are not part of any release.** What can be shared is the source.

## Install
- **PS3:** the ISO into the `PS3ISO` folder of webMAN MOD or multiMAN. The save goes to `dev_hdd0/game/FURA3DX00SAVE` (Mini: `FURA3DX01SAVE`).
- **PSP:** unpack `Fura3DXPlus-Micro.zip` at the top of the memory stick (PSP Go: or of its own storage), so that `PSP/GAME/Fura3DXPlus/EBOOT.PBP` is there, and start it from Game. The save is in that folder.
- **PSP, the ISO:** custom firmware gives an ISO only 24 MB unless told otherwise, and the game needs 48. Turn on its extra memory (ARK-4: `Use Extra Memory`; PRO: `Force High Memory`) and turn off its ISO cache. The save goes to `ms0:/Fura3DXPlus` (`ef0:` on a PSP Go without a card). With too little memory the game says so at the start.
- **RPCS3 / PPSSPP:** open the ISO.

## How it works
- One engine: `common/sync.sh` copies `src/` and applies `<console>/patches/port.patch`. After an edit in `<console>/build/src`, run `common/mkpatch.sh`. After a change in `src/`, run `sync.sh` again: it stops with `CONFLICT` if the patch no longer fits.
- `common/glcore.c` keeps the OpenGL ES state; `ps3/rsxgl.c` and `psp/gugl.c` draw it. PS3 shaders are translated ahead of time (`ps3/glsl2cg.py tools/vkprogs OUT`, then `OUT/shaders.bin` to `ps3/shaders/`): needed again when a shader changes.
- `ps3/mkpatched.py` turns the bytes round wherever the game touches arcade memory. The PSP has no doubles, so its physics run in single precision. Both gave the PC's result line for the test run.
- Free Drive hosts a one-player versus game, so `common/loopsock.c` is a network inside the machine's memory.

Tests, measurements and pitfalls: [`experimental/README.md`](../../experimental/README.md).
