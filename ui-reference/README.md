# Fura3DXPlus UI Reference Pack

This folder holds visual screenshots and structured catalogs extracted from the Linux build (`1280×720`, 16:9 Switch resolution) for designing and implementing custom menus and UI changes.

See [`docs/dev/UI_REFERENCE.md`](../docs/dev/UI_REFERENCE.md) for the full architectural and coding guide.

## Catalogs (`catalog/`)
- [`menu_screens.json`](catalog/menu_screens.json) — Index of 56 of the 61 `MENU_*` screens (`0..55`; the Fura screens `MENU_LOCAL_SETUP` … `MENU_FREEROAM`, `56..60`, are not catalogued yet), their C draw functions, categories, and types.
- [`ui_design_tokens.json`](catalog/ui_design_tokens.json) — Exact RGBA palette, typography scales, coordinate conversions, `draw_optlist` metrics, and `draw_selmenu` disc specs.
- [`menu_animations.json`](catalog/menu_animations.json) — Complete list of all 347 animations in `data/menu.bin` and 61 animations / 1,117 sprites in `data/menu_extra.bin`.

## Screenshot Gallery (`screenshots/`)

### 1. Attract & Boot
| File | Screen | Notes |
|---|---|---|
| `01_logo.png` | `MENU_LOGO` (3) | Boot maker logos |
| `02_prologue.png` | `MENU_PROLOGUE` (4) | Boot disclaimer / prologue |
| `03_title.png` | `MENU_TITLE` (1) | Title screen + arcade clock |
| `04_ranking.png` | `MENU_RANKING` (2) | Attract Time Attack ranking board |

### 2. Main Menu, Profile & Car Registration
| File | Screen | Notes |
|---|---|---|
| `05_main_menu.png` | `MENU_VS_SEL` (37, `SELMENU_MAIN`) | 3-disc Play / Settings / Exit |
| `06_save_slots.png` | `MENU_SAVE` (25) | 4-slot Save Data manager |
| `07_garage_grid.png` | `MENU_HAVE` (26) | 5-column Garage grid + Register New Car |
| `08_car_card_p1.png` | `MENU_CARD` (28, Page 1) | Car card summary + 3D car |
| `09_car_card_p2.png` | `MENU_CARD` (28, Page 2) | Car card Story / extended page |
| `10_maker_select.png` | `MENU_MAKER` (6) | Manufacturer select + Special Vehicles |
| `11_car_select.png` | `MENU_CAR` (7) | 3D car carousel + specs |
| `12_color_select.png` | `MENU_COLOR` (8) | 3D car paint turntable + swatches |
| `13_name_entry.png` | `MENU_NAME` (34) | 5-character name input grid |
| `14_starting_point.png` | `MENU_VS_SEL` (37, `SELMENU_TUNE`) | 2-disc Stock / Hell's Tuning |
| `15_transmission.png` | `MENU_VS_SEL` (37, `SELMENU_TRANS`) | 2-disc AT / MT with 3D car |

### 3. Play Modes, Car Settings & Dress-Up
| File | Screen | Notes |
|---|---|---|
| `16_play_mode_select.png` | `MENU_VS_SEL` (37, `SELMENU_MODE`) | 3-disc Solo / Versus Battle / Car Settings |
| `17_solo_game_mode.png` | `MENU_GAME` (10) | 3-disc Story / 10 Outrun / Time Attack |
| `18_car_settings_discs.png` | `MENU_VS_SEL` (37, `SELMENU_CAR`) | 4-disc Transmission / Customize / Meter & BGM / Delete |
| `19_customize_discs.png` | `MENU_VS_SEL` (37, `SELMENU_CUSTOM`) | 2-disc Dress-up Parts / Paint Color |
| `20_dressup_select.png` | `MENU_TG_SELECT` (32) | Dress-up category wheel + 3D car |
| `21_meter_bgm_cardset.png` | `MENU_CARDSET` (46) | Per-car Meter style & BGM sound source |
| `22_hp_balance_setting.png` | `MENU_SETTING` (9) | Power vs Handling HP slider + 3D car |

### 4. Race Setup Flows
| File | Screen | Notes |
|---|---|---|
| `23_story_level.png` | `MENU_ST_LEVEL` (14) | Story division level select |
| `24_story_rival.png` | `MENU_ST_RIVAL` (15) | Story episode cards + 3D miniature map |
| `25_ten_course.png` | `MENU_TEN_COURSE` (18) | 10 Outrun course card strip |
| `26_ten_level.png` | `MENU_TEN_LEVEL` (19) | 10 Outrun level boxes, medals & faces |
| `27_ta_course.png` | `MENU_COURSE` (12) | Time Attack course strip + map + traffic toggle |
| `28_day_bgm_select.png` | `MENU_BGM` (13) | Time zone (Day/Night) spin box + BGM list |
| `29_pre_race_title.png` | `MENU_PRE` (16) | Race title page + NOW LOADING |

### 5. Settings & Port-Native Custom Menus (`hud_ui_*`)
| File | Screen | Notes |
|---|---|---|
| `30_settings_discs.png` | `MENU_VS_SEL` (37, `SELMENU_SETTINGS`) | 3-disc Game / Controls / Sound |
| `31_game_options.png` | `MENU_OPTION` (24) | Game Options hub (`draw_optlist`) |
| `32_options_gameplay.png` | `MENU_GRAPHICS` (55, Gameplay) | Gameplay toggles & % slider (`draw_optlist`) |
| `33_options_display.png` | `MENU_GRAPHICS` (55, Display) | Display options (`draw_optlist`) |
| `34_options_graphics.png` | `MENU_GRAPHICS` (55, Graphics) | Graphics multi-step selectors (`draw_optlist`) |
| `35_options_vibration.png` | `MENU_RUMBLE` (51) | Vibration / HD Rumble sliders (`draw_optlist`) |
| `36_options_network.png` | `MENU_NETWORK` (54) | Network options + live connection diagnostics |
| `37_options_debug.png` | `MENU_HUDOPT` (48) | Debug readouts list (`draw_optlist`) |
| `38_options_information.png` | `MENU_PORTINFO` (50) | Fura3DXPlus Information / Credits / Notice page |
| `39_controls_bindings.png` | `MENU_BINDINGS` (47) | Tabbed Controls / Key / Pad / Axis bindings |
| `40_sound_volume.png` | `MENU_VOLUME` (49) | 8-channel bar Volume Mixer + Music Test |
| `41_display_black_level.png` | `MENU_DISPLAY` (53) | Black Level calibration screen |
| `42_versus_lobby.png` | `MENU_VS` (36) | LAN / Online Versus lobby (pure `hud_ui_*`) |
| `43_key_layout_editor.png` | `MENU_LAYOUT` (43) | Interactive touch key & HUD layout editor |

### 6. In-Race HUD & Pause Overlay
| File | Screen | Notes |
|---|---|---|
| `44_race_hud_arcade.png` | In-Race (`-1`) | Full Arcade HUD (meters, plate, map, timer, shifter) |
| `45_race_pause_overlay.png` | In-Race Pause | Pause overlay (CONTINUE / RESTART / EXIT discs) |
| `46_race_hud_touch.png` | In-Race (`--hud touch`) | Touch HUD with virtual pedals, steering & compact gauges |
| `47_race_hud_track_laps.png` | In-Race, DLC track (Tier B circuit) | Time attack boxes with `LAP n / N` in place of "till goal", `TOTAL TIME`, `LAP TIME` rows, `RECORD TIME` / `YOUR RECORD` |
| `48_race_hud_track_gates.png` | In-Race, DLC track (point to point) | The same with `GATE n / N` and `SECTION TIME` rows |
| `49_track_result.png` | Result page, DLC track | The stock result page after the `FINISH` banner: pack name, pack bests, a `SECTION n` row per lap / gate, `TOTAL TIME`, `Maximum Speed` |
| `50_race_hud_dlc_route.png` | In-Race, DLC route (Tier A) | The stock time attack HUD with the pack's own name over the minimap and its own record boxes |
| `51_result_dlc_route.png` | Result page, DLC route (Tier A) | The stock result page with the pack's name and best times, no ranking |

> **Note:** If you publish this repository publicly, consider adding `/ui-reference/screenshots/` to `.gitignore` since rendered screenshots contain original arcade visual assets. The JSON catalogs and markdown docs contain no copyrighted assets.
