# GEMINI.md — Fura3DXPlus Project Context

This project is **Fura3DXPlus**, a Nintendo Switch and Linux/PC port of *Wangan Midnight Maximum Tune 3DX+* (derived from Super3DX+ v1.1.2 / Super3DXPlus-NX / Re3DX+).

Read **[`AGENTS.md`](AGENTS.md)** for full project instructions, build commands, Switch rules, and repository conventions.

## Quick Reference for UI & Menu Work

- **Full UI Developer Guide:** [`docs/UI_REFERENCE.md`](docs/UI_REFERENCE.md)
- **Visual Reference Gallery & Catalogs:** [`ui-reference/README.md`](ui-reference/README.md)
  - Screenshots (`1280×720`): `ui-reference/screenshots/`
  - Screen Index (all 56 `MENU_*` screens): `ui-reference/catalog/menu_screens.json`
  - Colors, Font Scales & Layout Metrics: `ui-reference/catalog/ui_design_tokens.json`
  - Packed Animations (`menu.bin` + `menu_extra.bin`): `ui-reference/catalog/menu_animations.json`
- **Core UI Source Files:**
  - `src/menu.h` & `src/menu.c` — Menu state machine, `draw_optlist()` (`orow`), `draw_selmenu()`, and all screen renderers
  - `src/hud.h` & `src/hud.c` — Race HUD + immediate-mode `hud_ui_*` widget primitives & font renderer
  - `src/anm.h` & `src/anm.c` — Arcade `.anm` 2D sprite animation engine (`640×480` → `1024×768` at `1.6x`)
  - `tools/extrapack.py` — Custom baked disc icons & top-bar headlines (`data/menu_extra.bin`)
- **Fast Verification Workflow:**
  1. Build Linux binary: `python3 build.py exe --target linux`
  2. Capture any screen headlessly:
     `SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=<id> MT3DX_SHOT=16 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=18 ./build/linux/Fura3DXPlus Fura3DXPlus-Export/data --save /tmp/test_save --size 1280x720`
  3. Build Switch NRO (`0100F4A03D000000`, `platform/switch/icon.jpg`):
     `python3 build.py switch && cp -p platform/switch/Fura3DXPlus.nro output-switch/switch/Fura3DXPlus/Fura3DXPlus.nro`
