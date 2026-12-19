# GEMINI.md — Fura3DXPlus Project Context

This project is **Fura3DXPlus**, a Nintendo Switch and Linux/PC port of *Wangan Midnight Maximum Tune 3DX+* (derived from Super3DX+ v1.1.2 / Super3DXPlus-NX / Re3DX+).

Read **[`AGENTS.md`](AGENTS.md)** for full project instructions, build commands, Switch rules, and repository conventions.

## Quick Reference for UI & Menu Work

- **Full UI Developer Guide:** [`docs/dev/UI_REFERENCE.md`](docs/dev/UI_REFERENCE.md)
- **Visual Reference Gallery & Catalogs:** [`ui-reference/README.md`](ui-reference/README.md)
  - Screenshots (`1280×720`): `ui-reference/screenshots/`
  - Screen Index (56 of the 61 `MENU_*` screens; `MENU_LOCAL_SETUP`, `MENU_NPC_VS`, `MENU_DLC`, `MENU_LAB` and `MENU_FREEROAM` are not catalogued yet): `ui-reference/catalog/menu_screens.json`
  - Colors, Font Scales & Layout Metrics: `ui-reference/catalog/ui_design_tokens.json`
  - Packed Animations (`menu.bin` + `menu_extra.bin`): `ui-reference/catalog/menu_animations.json`
- **Core UI Source Files:**
  - `src/menu.h` & `src/menu.c` — Menu state machine, `draw_optlist()` (`orow`), `draw_selmenu()`, and all screen renderers
  - `src/hud.h` & `src/hud.c` — Race HUD + immediate-mode `hud_ui_*` widget primitives & font renderer
  - `src/anm.h` & `src/anm.c` — Arcade `.anm` 2D sprite animation engine (`640×480` → `1024×768` at `1.6x`)
  - `tools/extrapack.py` — Custom baked disc icons & top-bar headlines (`data/menu_extra.bin`)
- **Fast Verification Workflow (Unified `output/` Layout):**
  1. Build Linux & Switch outputs (reusing shared `output/data/`):
     `python3 setup.py --mode build --platforms linux,switch`
  2. Capture any screen headlessly:
     `SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=<id> MT3DX_SHOT=16 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=18 ./output/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1280x720`
  3. Always follow the **Multi-Platform Adaptation Rules** in `AGENTS.md` (`app_pad_only`, `app_pad_pair_row`, multi-pad `app_input_p`/`app_axis_p`/`app_rumble_p`, always-available 1P pause) when adding features so PC, Nintendo Switch, and future handheld/console targets all work seamlessly.
  4. **Feature Documentation Rule:** Every working implementation — as well as any researched feature that is **theoretically possible** and worth preserving for future work or other Super3DX+ forks — must have its own dedicated, fork-portable Markdown guide under `docs/` (clearly marking **Implemented** vs. **Theoretical / Planned**, using repo-relative links, and cross-linked from `README.md`, `AGENTS.md`, and `docs/ARCHITECTURE.md`).

---

## Handover Note Rule (mandatory for every agent)

- At the start of every session read **[`HANDOVER.md`](HANDOVER.md)**.
- Before finishing any session that changes code, tools, data formats or docs, **update `HANDOVER.md`** (update invariants / open items here, and add a new entry at the top of `docs/fura/SESSION_LOG.md`). Never record copyrighted data or private paths.
- If you delegate to another agent, tell it to follow this same rule.
