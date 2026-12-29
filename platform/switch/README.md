# Switch backend (`Fura3DXPlus`)

This folder contains the self-contained Nintendo Switch frontend (`main_switch.c`),
POSIX/GLES shims (`nxport.h`, `include/sys/mman.h`), and build scripts for
**Fura3DXPlus** (based on upstream Super3DX+ v1.1.2). Upstream `src/` files
stay mostly unmodified.

- **Guided Switch setup (recommended — reuses an already-built Linux/Windows/macOS port):**
  `./scripts/setup-switch.sh [path/to/Fura3DXPlus-Export]` (or `scripts\setup-switch.bat` on Windows)
- **Direct NRO build (devkitPro `make` — Windows MSYS2 / Linux / macOS):**
  `make -C platform/switch` (requires `DEVKITPRO`, `switch-sdl2`, `switch-mesa`, `switch-zlib`)
- **Direct NRO build (64-bit Linux and Windows; downloads devkitPro if there is none, needs no `make`):**
  `python3 platform/switch/build_switch.py`
- **Full instructions, controls, and SD-card layout:** [`docs/platforms/SWITCH.md`](../../docs/platforms/SWITCH.md)
- **Output:** `platform/switch/Fura3DXPlus.nro`, installed as `sdmc:/switch/Fura3DXPlus/Fura3DXPlus.nro`

No copyrighted game data or assets are stored here; copy your own converted
`data/` folder beside the `.nro` on the SD card.
