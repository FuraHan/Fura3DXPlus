# Menus and on-screen UI

How menus, arcade animations and the race HUD are drawn, and how to add a screen that looks right on PC, Switch and Android.

Pictures and lists to work from are in [`ui-reference/`](../../ui-reference/):

- [`ui-reference/screenshots/`](../../ui-reference/screenshots/): 1280×720 screenshots of the menus, the settings, the car and mode selects and the race HUD, from the Linux build.
- [`ui-reference/catalog/menu_screens.json`](../../ui-reference/catalog/menu_screens.json): all 69 `MENU_*` screens with their ids, draw functions, categories and screenshots. A new screen gets an entry here.
- [`ui-reference/catalog/ui_design_tokens.json`](../../ui-reference/catalog/ui_design_tokens.json): colours, text sizes, positions and the sizes of common parts.
- [`ui-reference/catalog/menu_animations.json`](../../ui-reference/catalog/menu_animations.json): the 347 animations of `data/menu.bin`, and 61 animations and 1,117 sprites of `data/menu_extra.bin`.

## 1. How a frame is put together

`menu_draw()` (`src/menu.c`) draws up to four layers, from back to front:

1. **Background (`src/anm.c`)**
   - `draw_back(ID.bg, clock % 600, fade)`: the light grey pattern (`menu_g_bg_image`).
   - `anm_draw(ID.line, clock % anm_frames(ID.line), fade)`: the moving horizon line (`menu_g_bg_line`).
   - Course and mode screens may use `draw_photo_bg(...)` instead, which fills a 16:9 screen to its edges.
2. **A 3D scene, on some screens (`menu_scene3d`, `draw3d`, `mini3d`)**
   - A turning car (`MENU_CAR`, `MENU_COLOR`, `MENU_SETTING`, `MENU_GARAGE`, `MENU_CARD`, `MENU_HAVE`, `MENU_TG_*`, `SELMENU_TRANS`) or a small model of the course (`MENU_COURSE`, `MENU_ST_RIVAL`, `MENU_VS_AREA`).
3. **The screen's own content**, in one of two ways:
   - **Arcade animations (`src/anm.h`):** from `data/menu.bin`, with additions and replacements from `data/menu_extra.bin`.
   - **The port's own widgets (`src/hud.h`, between `hud_ui_begin` and `hud_ui_end`):** the port's screens use these: `MENU_OPTION`, `MENU_GRAPHICS`, `MENU_RUMBLE`, `MENU_NETWORK`, `MENU_HUDOPT`, `MENU_VOLUME`, `MENU_BINDINGS`, `MENU_PORTINFO`, `MENU_VS`, `MENU_LAYOUT`, `MENU_DISPLAY`, `MENU_CARDSET`.
4. **Bars and overlays**
   - **Top bar:** `draw_title_bar(bars, k)` shows a baked title (`menu_extra.bin`, `EX_TITLE + 20 + k`). `draw_topbar(bars, fade, &swap)` swaps `T_TOPBAR_MES` instead. The `TIME ∞` badge is on the right.
   - **Bottom bar:** `draw_bottom(bars, fade)` draws the black bar and, unless `hud_style()` is `HUD_STYLE_TOUCH`, the arcade's button hints that `bottom_kind` asks for (`BK_HS_GD`, `BK_HS_BB_GD`, `BK_BP_GC`, `BK_BP_GC_VS` and others).
   - **Touch buttons:** `hud_draw_menu_keys(screen_w, screen_h, m->key_held, show_lr, show_back)`.
   - **Fade:** `anm_fill(0, 0, 0, 1.0f - fade)`, or white (`1, 1, 1`) on the way back to the title.

## 2. Coordinates and wide screens

There are two coordinate systems. Both start at the top left.

| | Size | Used by | To the other |
|---|---|---|---|
| Arcade | `640 × 480` | every `anm_draw*`, the `OPTL_*` constants, the layout in `menu.c` | multiply by `k = 1.6f` |
| Layout | `1024 × 768` | every `hud_ui_*`, the dials in `hud.c`, the pointer in `menu_touch(x, y)` | divide by `1.6f` |

### On a wide screen (`16:9`, as Switch's `1280×720`)

- The 4:3 middle is always `x ∈ [0, 1024]` (`[0, 640]` in arcade coordinates).
- `anm_edge()` gives the room beside it. On 16:9 that is about 170.67 layout pixels on each side, so the screen goes from `x = -170.67` to `x = 1194.67` (1365.33 wide).
- Keep everything a player can press inside the 4:3 middle. It then works on 4:3, on 16:9 and on an ultrawide monitor.
- `anm_fill(...)` and `draw_back(...)` fill the whole width by themselves.

## 3. The port's own style

Every screen the port has added (`MENU_OPTION`, `MENU_GRAPHICS`, `MENU_VOLUME`, `MENU_PORTINFO`, `MENU_BINDINGS`, `MENU_VS`) looks alike. New ones must too.

### Colours (`r, g, b, a` floats)

| Colour | RGBA | Hex | Used for |
|---|---|---|---|
| Orange | `1.0f, 0.42f, 0.05f, 1.0f` | `#FF6B0D` | The bar left of the chosen row (`4px` arcade), the line under a lit chip (`2px`) |
| Orange, thin line | `1.0f, 0.42f, 0.05f, 0.85f` | `#FF6B0D` | The line under the chosen row |
| Orange, text and arrows | `1.0f, 0.55f, 0.15f, 1.0f` | `#FF8C26` | Section headings (`#TITLE`), the moving `<` `>` arrows |
| Lit chip | `0.35f, 0.15f, 0.0f, 0.9f` | `#592600` | An ON / OFF chip that is on, or the box round a value |
| Unlit chip | `0.0f, 0.0f, 0.0f, 0.4f` | `#000000` | A chip that is not chosen |
| Row, even | `0.0f, 0.0f, 0.0f, 0.38f` | `#000000` | The darker strip |
| Row, odd | `0.0f, 0.0f, 0.0f, 0.25f` | `#000000` | The lighter strip |
| Text | `1.0f, 1.0f, 1.0f, 1.0f` | `#FFFFFF` | Row names, the value of a lit chip |
| Body text | `0.9f, 0.9f, 0.9f, 1.0f` | `#E6E6E6` | Paragraphs, diagnostics |
| Note at the bottom | `0.85f, 0.85f, 0.85f, 1.0f` | `#D9D9D9` | One or two lines of help (`y = 380` / `394` arcade) |
| Dim text | `1.0f, 1.0f, 1.0f, 0.45f` | `#FFFFFF` | The label of an unlit chip |

### Text (`hud_ui_text`)

- It uses the arcade's font 3 from `data/hud.bin` (ASCII `0x20..0x7E`, capitals with an outline and a shadow), or a 5×7 bitmap font if that is missing.
- `px` sets the size. A letter is about `7.0f * px` layout pixels high.

  | `px` | Used for |
  |---|---|
  | `4.0f` | The title in the top bar, when there is no baked one |
  | `3.0f` / `2.4f` | The name of an option row (normal / compact). It grows with the row and shrinks to fit |
  | `2.9f` | Section headings (`#CREDITS`, `#NOTICE`) |
  | `2.6f` / `2.0f` | Text in a chip (normal / compact) |
  | `2.2f` | Body text |
  | `1.7f` | The note at the bottom. With the touch HUD `3.0f` down to `2.0f`: the largest size that fits two lines |

- To centre text, measure it first with `hud_ui_text_width(str, px)`.

### Drawing calls (`src/hud.h`, `src/hud.c`)

They only work between `hud_ui_begin(screen_w, screen_h)` and `hud_ui_end()`:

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

## 4. Adding a menu

### A. A list of options (`draw_optlist`)

Use this for any page of settings, and for a page that leads to others. It takes care of the pad, the mouse and touch, scrolling, the sounds (`SND_CURSOR`, `SND_SELECT`, `SND_CANCEL`), the arrows, the shading of the rows and the note at the bottom.

- **Row height:** 40 units (640×480) with the touch HUD on every page. Otherwise the page's own `dy`: 28 for a long list.
- **Scrolling:** a list that fits shows whole. A longer one scrolls in a window of 6 rows (touch) or 8 rows of 28. It follows the finger and glides to a stop, with no snapping to a row. With a pad it eases to the chosen row.
- **Chosen row:** a brown tint over the whole row, the orange bar and the orange line. The row under a finger lights up; sliding off it cancels the press.
- **Text under a list** (connection info, a summary) goes between `optl_foot_begin()` and `optl_foot_end()`, so it scrolls with the rows.
- **START** is the last row in the array, left out of the list and drawn as a pill in the bottom bar (`PILL_START`).

1. Describe the rows with `orow` (`src/menu.c`):
```c
static int mymenu_rows(menu_state *m, orow r[OPTL_MAX]) {
  static const char *const MODES[3] = { "OFF", "LOW", "HIGH" };
  int n = 0;
  r[n++] = (orow){ "MY TOGGLE",  "ENABLES MY CUSTOM FEATURE",          OK_SWITCH, &m->my_toggle };
  r[n++] = (orow){ "MY SLIDER",  "STRENGTH IN 10% STEPS (0% - 100%)",  OK_PCT,    &m->my_pct };
  r[n++] = (orow){ "MY MODE",    "CYCLES THROUGH NAMED PRESETS",       OK_STEP,   &m->my_mode, 2, MODES };
  r[n++] = (orow){ "SUB MENU",   "OPENS ANOTHER SCREEN",               OK_SUB,    NULL };
  return n;
}
```
2. Add the screen to the switch in `optl_list_of()`: its rows, its selection and its row height. The pointer, the scrolling and the drawing all ask there.
3. Handle the input:
```c
static void mymenu_step(menu_state *m, const menu_in *in) {
  if (in->back) {
    snd_menu(SND_CANCEL);
    option_back_to(m, OK_SUB); /* or go(m, previous_screen) */
    return;
  }
  orow r[OPTL_MAX];
  int n = mymenu_rows(m, r);
  if (optl_step(m, r, n, &m->my_row, in)) {
    snd_menu(SND_SELECT);
    /* handle OK_SUB / OK_ACT row activation */
  }
}
```
4. Draw it:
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
  draw_optlist(m, screen_w, screen_h);
}
```

### B. Two, three or four discs (`SELMENU_*`, `draw_selmenu`)

The main menu (`PLAY / SETTINGS / EXIT`), Settings (`GAME / CONTROLS / SOUND`), the play mode (`Solo / Versus / Car Settings`) and the car settings (4 discs) are made this way.

- Add a `SELMENU_*` entry to the enum in `src/menu.c`.
- Add the discs' names and descriptions to `TEXT[][]` and `DESC[][]` in `draw_selmenu()`.
- You can bake pictures for them into `data/menu_extra.bin`: 256×256 discs and 512×64 headlines, `DISCS` / `TITLES` in `tools/extrapack.py`. Without a baked picture `draw_selmenu` draws a plain disc with text.

### C. A button in the bottom bar (a pill)

Add it to the `PILL_*` list, to `pills()` (when it shows, where, its text) and to `pill_press()` (what it does) in `src/menu.c`. The highlight, the arrows, the tap and the drawing come with it. Up, Down and VIEW only light a pill, `OK` presses it. Never let a direction or VIEW change something at once.

Draw every button with `hud_ui_button()`: rounded grey, and rounded orange when highlighted. `hud_ui_button_fade()` is the same with an opacity: for a screen fading in, or a button that cannot be pressed now. One that deletes something has a dark red `hud_ui_rrect()` under it (`draw_dlc()`, `md_draw_button()`). Highlighted by a pad and pressed by a mouse or finger look the same, so the shape never changes. Letters and arrows on the orange are white. The square brown chip is for values in a list (ON / OFF), not for buttons.

### D. A strip of cards

A sideways swipe moves a card strip one card per 88 units; a short quick one moves one card. Add the screen to `card_strip()`. It goes through the same left / right path as the pad, so the arcade's slide and sound stay.

Cards never jump: they slide over `AREA_MOVE` steps. Set `m->from` to the card left and `m->slide` to the steps, count `m->slide` down in the step function, take no other move until it is 0, then set `m->from` to -1 (swipes over several cards wait for that). Do not reset `m->t` for it: on most screens that starts the fade from black again. Example: `freeroam_step()` and `fr_card()`.

### E. A screen of your own (`hud_ui_*`)

The Free Cam (`src/freecam.c`) is an example: one `layout()` lists every button with its place, and both the drawing and the touch use that list, so they cannot differ. `hud_ui_edge()` tells how far the screen goes past the 1024 points.

For sliders, columns or pages of text, start from `draw_portinfo`, `draw_volume`, `draw_bindings`, `draw_vs` or `draw_display` in `src/menu.c`.

### Checklist for a new `MENU_*` screen

1. **`src/menu.h`:**
   - Add `MENU_MY_SCREEN` to `enum { MENU_MOVIE, ... }`.
   - Add what it has to remember to `menu_state` (`int my_row;` and so on).
2. **`src/menu.c`:**
   - Write `mymenu_enter()`, `mymenu_step()` and `draw_mymenu()`.
   - Let `menu_pointer()` find what a tap hits. A list only needs its case in `optl_list_of()`.
   - Call `mymenu_step(m, &in)` from the switch in `menu_update()`.
   - Add `case MENU_MY_SCREEN:` to the `bottom_kind` switch in `menu_draw()`, usually with `BK_HS_BB_GD` (select, cancel, decide).
   - Add `if (m->screen == MENU_MY_SCREEN)` to `menu_draw()`: fade in, `draw_mymenu`, `hud_draw_menu_keys`, `anm_fill`.
   - If it shows a car in 3D, handle it in `menu_scene3d()`.
   - If its settings are saved, read and write them in `src/app.c` (the `option` file; it is written when `m->garage_changed = 1`).
3. **Check it:**
   - Take a screenshot on Linux: `SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=<id> MT3DX_SHOT=16 MT3DX_AUTOQUIT=18 build/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1280x720`
   - Build for Switch: `python3 build.py switch`.

## 5. Input (`menu_in`)

A screen never reads SDL keys or Switch buttons itself. It gets a `menu_in` (`src/menu.h`):

| Field | Means | Comes from |
|---|---|---|
| `dx` (`-1`, `0`, `+1`) | left, right | D-pad, left stick, steering, the touch arrows |
| `dy` (`-1`, `0`, `+1`) | up, down | D-pad, left stick, the shifter |
| `ok` | decide | `A` on Switch, gas, Enter, a tap on the chosen item |
| `back` | cancel | `B` / `ZL` on Switch, brake, Esc, the Back button |
| `view` | the other function, or the next page | `Y` / `-` on Switch, the View button |
| `select`, `tab` | an item or chip itself | `menu_pointer()`, for mouse and touch |
| `any` | any press | for screens that any button closes |

On Switch `platform/switch/main_switch.c` replaces `bind_name` and `bind_axis_name` (`-Wl,--wrap`), so that the Controls menu shows the console's names (`A`, `B`, `X`, `Y`, `ZL`, `ZR`, `L`, `R`, `+`, `-`), or those of one Joy-Con held sideways. The Free Cam's names are in `PAD_KEY` (`src/freecam.c`); a frontend says which controller it is with `app_pad_kind()`. A new hint for a pad button takes its name from there.

### Where BACK goes

BACK returns to the screen that opened this one, with the disc or row it was opened from selected.

| Screen | BACK goes to |
|---|---|
| Play type discs (Single Player / Local Multi / Lab), Settings, Extras | The main menu |
| Garage; maker select of a save without a car | The play type discs; the Lab, if the Lab opened it. Lite: the main menu |
| Local Multi, Experimental Lab | The play type discs |
| NPC Versus | The versus select, on its disc; the Lab, if the Lab opened it |
| Car viewer, MODS, DLC Manager, Benchmark | Extras, on their row. An editor or a page of MODS goes back to its tab first |
| Local modes, 1P's maker select | The setup page. On a CPU's maker select: the car chosen before it |
| Local modes, course cards | A vote is taken back first. Then the cars: the last CPU's if you choose them, otherwise every player's. The setup page if there is no car to choose. Only 1P's BACK leaves the page |
| Time attack ranking | The course select |
| Free Drive, Open Roam | The game mode select, on the disc that was selected; the Lab, if the Lab opened it |
| DLC maps, DLC courses, and a race started there | The area or course select. The race returns to the DLC list |
| A race of Local Multi or NPC Versus | Its setup page |

In code: `go()` always selects the first item. To return to a screen use its `..._enter()` function (`selmenu_enter()`,
`car_select_enter()`), which selects the right one. `START` and `LAUNCH` are never highlighted when their page opens.

## 6. Taking the reference screenshots again (Linux)

Build the game:

```bash
python3 build.py exe --target linux
```

Take a screen at the Switch's `1280×720`. No window opens:

```bash
SDL_VIDEODRIVER=offscreen \
MT3DX_AUTOSTART=1 \
MT3DX_GOTO=24 \
MT3DX_SHOT=16 \
MT3DX_SHOT_DIR=/tmp/shots \
MT3DX_AUTOQUIT=18 \
./build/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1280x720
```

The hooks used most (all of them: [`docs/TESTING.md`](../TESTING.md)):

- `MT3DX_GOTO=<enum_id>`: goes to a `MENU_*` screen once the logos are over (about 14 s).
- `MT3DX_SCRIPT="<screen>:<@ACTION|x,y>[+];..."`: presses through several screens (`@LEFT`, `@RIGHT`, `@UP`, `@DOWN`, `@OK`, `@BACK`, `@VIEW`, `@PAUSE`).
- `--hud touch`: shows the touch controls, and the `MENU_LAYOUT` editor.
- `MT3DX_PAUSEAT=<frame>`: opens the pause menu in a race.

## 7. Baked discs and headlines

The discs `Single Player`, `Local Multi`, `NPC versus` and `Experimental Lab`, and the red headlines `"Select play mode"`, `"Local multiplayer"`, `"NPC versus battle"` and `"Experimental lab"`, are Fura3DXPlus's own pictures. [`tools/pack_fura_discs.py`](../../tools/pack_fura_discs.py) puts them into `output/data/menu_extra.bin`, and with `--gen-header src/fura_discs_bin.h` into the program itself, for data without them (`NPC versus` and its line are in the lettering of `LAN versus`, drawn by `npc_versus()`):

- `build_fura_sprites()` draws the discs, the strips behind the descriptions and the headlines at a larger size (`SS = vsdiscs.SS`) and scales them down. Their ids start at `EX_DISC_BASE` (`116000+`) and `EX_TITLE_BASE` (`116100+`).
- [`tools/extrapack.py`](../../tools/extrapack.py) calls it, so they are still there after you convert the data again, with an Export, Japan or Gemballa dump. While you work on the pictures, `tools/pack_fura_discs.py` can also change an existing `menu_extra.bin`.

## 8. HUD and result page of DLC courses (`v1.3.3`)

Screenshots: [`ui-reference/screenshots/`](../../ui-reference/screenshots/) `47` to `51`. Code: `src/hud.c` (`hud_set_track`, `draw_track_sprites`, `draw_track_text`, `hud_set_ta_name`), `src/menu.c` (`draw_result_name`).

- **Tier B track (circuit / point to point).** Same boxes as the arcade time attack, nothing new drawn in the port style. Top left, where "till goal" is: the word `LAP` (`GATE` point to point) and `n / N` in the big goal digits (`SPR_GOAL_DIGIT` at x 10 and 100, y 30 in the 640x480 HUD space). Under it the red `TOTAL TIME` pill with the running total (`SPR_TA_PILL`, `SPR_TA_TOTAL`, y 85). Under that, the row title `LAP TIME` (`SECTION TIME` point to point) and up to four rows (y 136 + 18 k): a row per finished lap or gate and the one in progress last, with its number at x -6. Top right: the stock `RECORD TIME` / `YOUR RECORD` boxes, fed with the pack's best total. The minimap is hidden (a track has none yet).
- **Tier B result page.** The stock result page (as a Tier A route and a stock course show it), after the `FINISH` banner: the pack's name in place of the course name, `Total best time` / `Car type best time` / `Personal best time` from the pack's best, one `SECTION n` row per lap (per gate point to point; the first seven, the page's limit), `TOTAL TIME`, `Maximum Speed`, no ranking. Filled by `track_result()` in `src/app.c`; no page of its own.
- **Tier A route.** The stock HUD and result page; only the texts that name the course change: the name box over the minimap is a black strip with the pack's name in white (text shrinks to fit 150 units), and the result page's course-name sprite is replaced by the same name in the title place (x 222, y 70 at 1024x768); the ranking line is hidden.
- When a pack has no record yet the boxes read `-'--"---`.
