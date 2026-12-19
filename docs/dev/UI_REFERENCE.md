# Fura3DXPlus UI & Custom Menu Reference

This guide documents how menus, arcade animations, custom port UI screens, and race HUDs are built in **Fura3DXPlus**, so you can recreate existing screens or build brand-new custom menus cleanly across Linux/PC and Nintendo Switch.

Visual captures and machine-readable catalogs live in [`ui-reference/`](../../ui-reference/):
- [`ui-reference/screenshots/`](../../ui-reference/screenshots/) — 1280×720 screenshots of menus, settings, car/mode selectors, and race HUDs captured from the Linux build.
- [`ui-reference/catalog/menu_screens.json`](../../ui-reference/catalog/menu_screens.json) — 56 of the 61 `MENU_*` screens (not yet `MENU_LOCAL_SETUP`, `MENU_NPC_VS`, `MENU_DLC`, `MENU_LAB`, `MENU_FREEROAM`) with IDs, draw functions, and categories.
- [`ui-reference/catalog/ui_design_tokens.json`](../../ui-reference/catalog/ui_design_tokens.json) — Exact colors, font scales, coordinates, and reusable component metrics.
- [`ui-reference/catalog/menu_animations.json`](../../ui-reference/catalog/menu_animations.json) — All 347 animations in `data/menu.bin` and 61 animations / 1,117 sprites in `data/menu_extra.bin`.

---

## 1. UI Architecture & Rendering Layers

Every menu frame in `menu_draw()` (`src/menu.c`) composites up to **four layers** back-to-front:

1. **Animated Arcade Background (`src/anm.c`)**
   - `draw_back(ID.bg, clock % 600, fade)` — subtle animated light-grey grid/waves (`menu_g_bg_image`).
   - `anm_draw(ID.line, clock % anm_frames(ID.line), fade)` — sweeping horizon scanline motif (`menu_g_bg_line`).
   - Course/mode screens may instead call `draw_photo_bg(...)` which expands edge-to-edge on 16:9 displays.
2. **Optional 3D Backdrop (`menu_scene3d` + `draw3d` / `mini3d`)**
   - Turntable cars (`MENU_CAR`, `MENU_COLOR`, `MENU_SETTING`, `MENU_GARAGE`, `MENU_CARD`, `MENU_HAVE`, `MENU_TG_*`, `SELMENU_TRANS`) or 3D miniature course maps (`MENU_COURSE`, `MENU_ST_RIVAL`, `MENU_VS_AREA`).
3. **Screen Content (Arcade `.anm` Sprites OR Port-Native `hud_ui_*` Widgets)**
   - **Arcade `.anm` layer (`src/anm.h`):** Draws baked 2D animations from `data/menu.bin` + overrides/extras from `data/menu_extra.bin`.
   - **Port-native UI layer (`src/hud.h`):** Immediate-mode GLES2 vector/sprite UI (`hud_ui_begin` … `hud_ui_end`) used for all custom port screens (`MENU_OPTION`, `MENU_GRAPHICS`, `MENU_RUMBLE`, `MENU_NETWORK`, `MENU_HUDOPT`, `MENU_VOLUME`, `MENU_BINDINGS`, `MENU_PORTINFO`, `MENU_VS`, `MENU_LAYOUT`, `MENU_DISPLAY`, `MENU_CARDSET`).
4. **Standard Chrome & Overlays**
   - **Top Bar:** `draw_title_bar(bars, k)` (uses baked title art from `menu_extra.bin` at `EX_TITLE + 20 + k`) or `draw_topbar(bars, fade, &swap)` replacing `T_TOPBAR_MES`. Includes the animated `TIME ∞` badge on the right.
   - **Bottom Bar:** `draw_bottom(bars, fade)` renders the black bottom bar and — when `hud_style() != HUD_STYLE_TOUCH` — automatically overlays animated arcade control hints based on `bottom_kind` (`BK_HS_GD`, `BK_HS_BB_GD`, `BK_BP_GC`, `BK_BP_GC_VS`, etc.).
   - **Touch Overlay Keys:** `hud_draw_menu_keys(screen_w, screen_h, m->key_held, show_lr, show_back)`.
   - **Screen Fade:** `anm_fill(0, 0, 0, 1.0f - fade)` (or white `1, 1, 1` when returning to Title).

---

## 2. Coordinate Systems & 16:9 Widescreen Handling

There are **two** 2D coordinate spaces in the codebase:

| Space | Dimensions | Used By | Conversion |
|---|---|---|---|
| **Arcade Space** | `640 × 480` (top-left origin) | All `anm_draw*` calls, `OPTL_*` constants, `menu.c` layout math | Multiply by `k = 1.6f` to get Layout Space |
| **Layout Space** | `1024 × 768` (top-left origin) | All `hud_ui_*` calls, `hud.c` gauges, `menu_touch(x, y)` pointer coordinates | Divide by `1.6f` to get Arcade Space |

### Widescreen (`16:9`, e.g., Switch `1280×720`)
- The central `4:3` safe area always spans `x ∈ [0, 1024]` (`[0, 640]` in arcade space).
- On `16:9`, `anm_edge()` returns the extra horizontal margin on each side (`≈ 170.67` layout px, making full width `1365.33` layout px from `x = -170.67` to `x = 1194.67`).
- Keep interactive elements inside the central `4:3` region (`x ∈ [0, 640]` arcade / `[0, 1024]` layout) so menus work identically on `4:3`, `16:9` Switch, and ultrawide PC monitors.
- `anm_fill(...)` and `draw_back(...)` automatically cover the full widescreen width.

---

## 3. Visual Design System (Port-Native UI Style)

All custom port screens (`MENU_OPTION`, `MENU_GRAPHICS`, `MENU_VOLUME`, `MENU_PORTINFO`, `MENU_BINDINGS`, `MENU_VS`) share a cohesive visual language:

### Color Palette (`r, g, b, a` floats)
| Token | RGBA | Hex | Usage |
|---|---|---|---|
| Accent Orange (Primary) | `1.0f, 0.42f, 0.05f, 1.0f` | `#FF6B0D` | Selected row left bar (`4px` arcade), chip bottom underline (`2px`) |
| Accent Orange (Hairline) | `1.0f, 0.42f, 0.05f, 0.85f` | `#FF6B0D` | Selected row bottom separator |
| Accent Orange (Text/Arrows) | `1.0f, 0.55f, 0.15f, 1.0f` | `#FF8C26` | Section headings (`#TITLE`), animated `<` `>` triangles |
| Active Chip Fill | `0.35f, 0.15f, 0.0f, 0.9f` | `#592600` | Lit ON/OFF chip or multi-step value box |
| Inactive Chip Fill | `0.0f, 0.0f, 0.0f, 0.4f` | `#000000` | Unselected chip background |
| Row Background (Even) | `0.0f, 0.0f, 0.0f, 0.38f` | `#000000` | Alternating dark translucent strip |
| Row Background (Odd) | `0.0f, 0.0f, 0.0f, 0.25f` | `#000000` | Alternating lighter translucent strip |
| Primary Text | `1.0f, 1.0f, 1.0f, 1.0f` | `#FFFFFF` | Row names, active chip values |
| Body Text | `0.9f, 0.9f, 0.9f, 1.0f` | `#E6E6E6` | Paragraphs, diagnostics |
| Footer Note Text | `0.85f, 0.85f, 0.85f, 1.0f` | `#D9D9D9` | Bottom 1–2 line contextual help (`y = 380` / `394` arcade) |
| Dim Text | `1.0f, 1.0f, 1.0f, 0.45f` | `#FFFFFF` | Inactive chip labels |

### Typography (`hud_ui_text`)
- Uses **arcade font 3** packed in `data/hud.bin` (ASCII `0x20..0x7E`, uppercase-styled outlined glyphs with automatic dark drop shadow), falling back to a 5×7 bitmap font if missing.
- `px` parameter controls scale (height ≈ `7.0f * px` in layout points):
  - `4.0f` — Fallback top bar title
  - `3.0f` / `2.4f` — Option row labels (normal / compact)
  - `2.9f` — Section headings (`#CREDITS`, `#NOTICE`)
  - `2.6f` / `2.0f` — Chip text (normal / compact)
  - `2.2f` — Body copy
  - `1.7f` — Bottom footer description notes
- Measure width before centering: `hud_ui_text_width(str, px)`.

### `hud_ui_*` Primitives (`src/hud.h` / `src/hud.c`)
Always wrap calls between `hud_ui_begin(screen_w, screen_h)` and `hud_ui_end()`:
```c
hud_ui_begin(screen_w, screen_h);
hud_ui_rect(x, y, w, h, r, g, b, a);                  // Solid rectangle
hud_ui_rrect(x, y, w, h, radius, r, g, b, a);         // Filled rounded rectangle
hud_ui_srrect(x, y, w, h, radius, width, r, g, b, a); // Stroked rounded border
hud_ui_tri(x0, y0, x1, y1, x2, y2, r, g, b, a);       // Solid triangle (arrows)
hud_ui_button(x, y, w, h, held);                      // Glossy touch-style button
hud_ui_text(str, x, y, px, r, g, b, a);               // Outlined shadowed text
hud_ui_end();
```

---

## 4. How to Create a New Custom Menu

### Pattern A — Reusable Options / Settings List (`draw_optlist` — Recommended!)
This is the fastest way to add any settings page, cheat/mod menu, or sub-menu hub. It automatically handles D-pad/stick navigation, mouse/touch tapping, audio cues (`SND_CURSOR`, `SND_SELECT`, `SND_CANCEL`), animated arrows, alternating row shading, and bottom help notes.

1. **Define rows using `orow` (`src/menu.c`):**
```c
static int mymenu_rows(menu_state *m, orow r[8]) {
  static const char *const MODES[3] = { "OFF", "LOW", "HIGH" };
  int n = 0;
  r[n++] = (orow){ "MY TOGGLE",  "ENABLES MY CUSTOM FEATURE",          OK_SWITCH, &m->my_toggle };
  r[n++] = (orow){ "MY SLIDER",  "STRENGTH IN 10% STEPS (0% - 100%)",  OK_PCT,    &m->my_pct };
  r[n++] = (orow){ "MY MODE",    "CYCLES THROUGH NAMED PRESETS",       OK_STEP,   &m->my_mode, 2, MODES };
  r[n++] = (orow){ "SUB MENU",   "OPENS ANOTHER SCREEN",               OK_SUB,    NULL };
  return n;
}
```
2. **Write the step handler:**
```c
static void mymenu_step(menu_state *m, const menu_in *in) {
  if (in->back) {
    snd_menu(SND_CANCEL);
    option_back_to(m, OK_SUB); /* or go(m, previous_screen) */
    return;
  }
  orow r[8];
  int n = mymenu_rows(m, r);
  if (optl_step(m, r, n, &m->my_row, in)) {
    snd_menu(SND_SELECT);
    /* handle OK_SUB / OK_ACT row activation */
  }
}
```
3. **Write the draw function:**
```c
static void draw_mymenu(const menu_state *m, int clock, int bars, float screen_w, float screen_h) {
  const float k = 1.6f;
  draw_back(ID.bg, clock % 600, 1);
  anm_draw(ID.line, clock % anm_frames(ID.line), 1);
  draw_bottom(bars, 1);
  /* Use draw_title_bar(bars, k) if baked in menu_extra.bin, otherwise blank topbar + text: */
  anm_swap none = { anm_sprite(T_TOPBAR_MES), -1 };
  draw_topbar(bars, 1, &none);
  hud_ui_begin(screen_w, screen_h);
  hud_ui_text("MY CUSTOM MENU", 24.0f * k, 34.0f * k, 4.0f, 1, 1, 1, 1);
  hud_ui_end();
  orow r[8];
  int n = mymenu_rows((menu_state *)m, r);
  draw_optlist(m, r, n, m->my_row, optl_dy(n), screen_w, screen_h);
}
```

### Pattern B — 2 / 3 / 4-Disc Selector (`SELMENU_*` / `draw_selmenu`)
Used for Main Menu (`PLAY / SETTINGS / EXIT`), Settings (`GAME / CONTROLS / SOUND`), Play Mode (`Solo / Versus / Car Settings`), and Car Settings (4 discs).
- Add a new `SELMENU_*` enum entry in `src/menu.c`.
- Add its disc labels and descriptions to `TEXT[][]` and `DESC[][]` in `draw_selmenu()`.
- Optionally bake matching 256×256 disc sprites & 512×64 top-bar headlines in `tools/extrapack.py` (`DISCS` / `TITLES`) into `data/menu_extra.bin` — if a baked sprite isn't present, `draw_selmenu` automatically falls back to vector discs + text!

### Pattern C — Freeform Custom Screen (`hud_ui_*`)
Use `draw_portinfo`, `draw_volume`, `draw_bindings`, `draw_vs`, or `draw_display` in `src/menu.c` as templates when building dashboards, sliders, multi-column grids, or text pages.

### End-to-End Checklist for Adding a New `MENU_*` Screen
1. **`src/menu.h`**:
   - Add `MENU_MY_SCREEN` to the `enum { MENU_MOVIE, ... }` list.
   - Add any persistent or transient fields (`int my_row;`, etc.) to `menu_state`.
2. **`src/menu.c`**:
   - Add `mymenu_enter()`, `mymenu_step()`, and `draw_mymenu()`.
   - Hook pointer hit-testing in `menu_pointer()` (e.g. `optl_pointer(m, in, r, n, optl_dy(n))`).
   - Dispatch `mymenu_step(m, &in)` inside `menu_update()`'s screen switch.
   - Add `case MENU_MY_SCREEN:` to `bottom_kind` switch in `menu_draw()` (usually `BK_HS_BB_GD` for Select / Cancel / Decide).
   - Add `if (m->screen == MENU_MY_SCREEN)` in `menu_draw()` (with fade-in, `draw_mymenu`, `hud_draw_menu_keys`, `anm_fill`).
   - (Optional) If it shows a 3D car, handle `MENU_MY_SCREEN` in `menu_scene3d()`.
   - (Optional) If settings should persist across restarts, serialize/deserialize them in `src/app.c` (`option` file load/save, triggered whenever `m->garage_changed = 1`).
3. **Verify on Linux + Switch**:
   - Test instantly via headless Linux screenshot:
     `SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=<id> MT3DX_SHOT=16 MT3DX_AUTOQUIT=18 build/linux/super3dx Super3DXPlus-Export/data --save /tmp/test_save --size 1280x720`
   - Rebuild Switch NRO: `python3 build.py switch`.

---

## 5. Input Abstraction (`menu_in`)

Screens never read raw SDL keys or Switch buttons directly. Everything goes through `menu_in` (`src/menu.h`):
- `dx` (`-1`, `0`, `+1`): Left/Right (D-pad / Left Stick / Steering / Touch L/R)
- `dy` (`-1`, `0`, `+1`): Up/Down (D-pad / Left Stick / Shifter)
- `ok`: Confirm (Switch `A` / Gas / Enter / Tap on selected item)
- `back`: Cancel (Switch `B` / `ZL` / Brake / Esc / Back button)
- `view`: Secondary / Page switch (Switch `Y` / `-` / View button)
- `select` / `tab`: Direct item & chip index produced by touch/mouse `menu_pointer()`
- `any`: Any press (used by dismissible screens)

On Nintendo Switch, `platform/switch/main_switch.c` wraps `bind_name` and `bind_axis_name` via `-Wl,--wrap` so the Controls menu displays physical Switch labels (`A`, `B`, `X`, `Y`, `ZL`, `ZR`, `L`, `R`, `+`, `-`).

---

## 6. Re-Capturing UI Reference Screenshots (Linux)

Build the latest Linux executable:
```bash
python3 build.py exe --target linux
```

Capture any screen headlessly at Nintendo Switch native `1280×720` resolution (no window opens on screen):
```bash
SDL_VIDEODRIVER=offscreen \
MT3DX_AUTOSTART=1 \
MT3DX_GOTO=24 \
MT3DX_SHOT=16 \
MT3DX_SHOT_DIR=/tmp/shots \
MT3DX_AUTOQUIT=18 \
./build/linux/super3dx Super3DXPlus-Export/data --save /tmp/test_save --size 1280x720
```

Useful test hooks (see [`docs/TESTING.md`](../TESTING.md) for the full list):
- `MT3DX_GOTO=<enum_id>` — Jump directly to any `MENU_*` screen after boot logos finish (~14 s).
- `MT3DX_SCRIPT="<screen>:<@ACTION|x,y>[+];..."` — Automate multi-step navigation (`@LEFT`, `@RIGHT`, `@UP`, `@DOWN`, `@OK`, `@BACK`, `@VIEW`, `@PAUSE`).
- `--hud touch` — Switch to Touch HUD layout (including `MENU_LAYOUT` editor).
- `MT3DX_PAUSEAT=<frame>` — Automatically open the in-race pause overlay.

---

## 7. Custom Baked Arcade Discs & Topbar Headlines

Fura3DXPlus bakes custom arcade selector discs (**`Single Player`**, **`Local Multi`**, **`NPC versus`**, **`Experimental Lab`**) and glowing red topbar headlines (**`"Select play mode"`**, **`"Local multiplayer"`**, **`"NPC versus battle"`**, **`"Experimental lab"`**) into `output/data/menu_extra.bin` using [`tools/pack_fura_discs.py`](../../tools/pack_fura_discs.py) (called automatically by [`tools/extrapack.py`](../../tools/extrapack.py)):

- `build_fura_sprites()` generates supersampled (`SS = vsdiscs.SS`) disc icons, translucent description bands, and glowing red headlines into `EX_DISC_BASE` (`116000+`) and `EX_TITLE_BASE` (`116100+`).
- Calling it inside `extrapack.py` ensures custom discs never revert when rebuilding `output/data/` for Export, Japan, or Gemballa dumps; `tools/pack_fura_discs.py` can also patch an existing `menu_extra.bin` in-place during rapid UI iteration.

---

## 8. DLC Course HUD & Result Page (v1.3.3)

Screenshots: [`ui-reference/screenshots/`](../../ui-reference/screenshots/) `47` to `51`. Code: `src/hud.c` (`hud_set_track`, `draw_track_sprites`, `draw_track_text`, `hud_set_ta_name`), `src/menu.c` (`draw_result_name`).

- **Tier B track (circuit / point to point).** Same boxes as the arcade time attack, nothing new drawn in the port style. Top left, where "till goal" is: the word `LAP` (`GATE` point to point) and `n / N` in the big goal digits (`SPR_GOAL_DIGIT` at x 10 and 100, y 30 in the 640x480 HUD space). Under it the red `TOTAL TIME` pill with the running total (`SPR_TA_PILL`, `SPR_TA_TOTAL`, y 85). Under that, the row title `LAP TIME` (`SECTION TIME` point to point) and up to four rows (y 136 + 18 k): a row per finished lap or gate and the one in progress last, with its number at x -6. Top right: the stock `RECORD TIME` / `YOUR RECORD` boxes, fed with the pack's best total. The minimap is hidden (a track has none yet).
- **Tier B result page.** The stock result page (as a Tier A route and a stock course show it), after the `FINISH` banner: the pack's name in place of the course name, `Total best time` / `Car type best time` / `Personal best time` from the pack's best, one `SECTION n` row per lap (per gate point to point; the first seven, the page's limit), `TOTAL TIME`, `Maximum Speed`, no ranking. Filled by `track_result()` in `src/app.c`; no page of its own.
- **Tier A route.** The stock HUD and result page; only the texts that name the course change: the name box over the minimap is a black strip with the pack's name in white (text shrinks to fit 150 units), and the result page's course-name sprite is replaced by the same name in the title place (x 222, y 70 at 1024x768); the ranking line is hidden.
- When a pack has no record yet the boxes read `-'--"---`.
