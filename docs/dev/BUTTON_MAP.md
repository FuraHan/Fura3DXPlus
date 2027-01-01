# Button map: what every key and button already does

Read this **before binding a key, pad button or menu action to a new feature**, and add the new use here in the same change. The
bindable defaults live in `src/bind.c` (`bind_context_defaults`); the fixed ones are in `platform/sdl2/main_sdl.c` (the `SDL_KEYDOWN`
case), `platform/switch/main_switch.c`, `src/app.c` (`app_input`) and `src/freecam.c`. How the menus read input is in
[`../INPUT.md`](../INPUT.md).

A key that is free in one context can still clash: the menu, the race and the Free Cam each read the same physical key, and the fixed
keys below fire **in addition** to whatever a binding does with them.

## 1. Menus (bindable: OPTION > KEY BINDINGS)

| Action | Keyboard | Pad (Switch name) |
|---|---|---|
| LEFT / RIGHT / UP / DOWN | arrows | d-pad, left stick |
| OK | Enter, Space | A, `+` (Start) |
| BACK | Backspace, X | B, ZL |
| VIEW | **Tab**, C | Y, `-` (Back) |

`VIEW` is the screen's own extra key. What it does per screen (a new screen must not give it a second meaning on a screen where it
already has one):

| Screen | VIEW (Tab / C / Y / `-`) | Other own keys |
|---|---|---|
| `MENU_COURSE` (time attack course select) | highlights `TRAFFIC` | pills: `RANKING` (DOWN lights it), `TRAFFIC`, `DLC COURSES` (Full, UP), `GEARS` (Full, only with a modded car that has gears of its own). Holding the chosen card opens the ranking |
| `MENU_RANKVIEW` (time attack ranking) | the next course | LEFT / RIGHT: the course; UP / DOWN or a tap on the button: `ARCADE GEARS` / `OWN GEARS` (Full); BACK: the course select |
| `MENU_GAME` | highlights `FREE DRIVE` | pills: `FREE DRIVE`, `OPEN ROAM` (Full) |
| `MENU_VS_AREA` in FREE DRIVE / OPEN ROAM | Open Roam: highlights `TRAFFIC` | pills: `TRAFFIC` (Open Roam), `DLC MAPS` (Full), `GEARS` (Full, modded cars) |
| `MENU_FREEROAM` (DLC maps / courses) | highlights `TIME` | pills: `SPAWN` (maps) or `TRAFFIC` (Tier A), `TIME`, `STOCK MAPS`, `GEARS` (modded cars) |
| The course's page and the cars coming in before a local race | | OK, `START` or a tap: skip. BACK does nothing |
| `MENU_LOCAL_SETUP`, `MENU_NPC_VS`, `MENU_LAB` | | the last stop after the rows is the `START` / `LAUNCH` pill |
| `MENU_DLC` (DLC manager) | uninstall (twice) | LEFT / RIGHT: the filter tabs; OK: ON / OFF |
| `MENU_MODS`, the lists | | UP from the list: the tabs; LEFT / RIGHT there change the tab. RIGHT from the list: what can be done with the chosen mod |
| `MENU_MODS`, the editors | | OK on a tool holds it: arrows or left stick work it, the right stick or `Q` / `E` change size and turn, OK or BACK let go. The wheel changes the size, on `UV` the zoom |
| `MENU_MODS`, a text field | | `LB` / `RB`, arrows, `Home`, `End`: the cursor. Ctrl+V pastes. BACK cancels |
| `MENU_MODS`, the file list (Switch) | | UP / DOWN: the files; OK takes one; BACK closes |
| Time zone and music | the next music | |
| Card check | METER / BGM | UP: dress-up |
| Car setting | STOCK / FULL TUNE | |
| Name | next page | |
| Online join screen (`MENU_VS`, direct connect) | the system keyboard (Switch / Android) | Ctrl+A / C / X / V on a PC keyboard; typing fills the field |
| Ghost Versus / server screens (upstream) | see [`../GHOST.md`](../GHOST.md) and [`../VERSUS.md`](../VERSUS.md) | |
| Story level | UNLOCK ALL CHAPTERS | LEFT / RIGHT: chapters page |
| Garage | the bin (twice) | |
| Dress-up wheel, vinyl | next colour | |
| Key layout (touch) | next group | OK: to the panel's buttons (LEFT / RIGHT choose, OK presses, UP back to moving) |
| Key bindings | switches the menu / race list | |

**Pills** (the buttons in the bottom bar) are highlighted first and pressed second. DOWN goes from the cards to the first pill, then the next,
and back to the cards; UP goes the other way round. LEFT / RIGHT move to the pill on that side, or back to the cards. OK presses the lit
pill, BACK leaves the screen. A tap presses a pill at once. A new button on these screens is a new pill (`pills()` in `src/menu.c`), not a
new key.

**Lists** wrap: UP on the first row goes to the last one (or the `START` pill). Only a fresh press wraps, a held key stops at the end. A
swipe, the scroll bar and the mouse wheel scroll a list without moving the selection.

**Choosing CPU cars** (Local Multi and NPC Versus with `CPU CARS` / `RIVAL CARS: CHOOSE`): 1P's buttons work the CPU's screen once its own
car is done. BACK on a CPU's maker select opens the car chosen before it. BACK on the course cards takes a vote back, then (1P) opens the cars
again. Where BACK goes from every screen: [`UI_REFERENCE.md`](UI_REFERENCE.md) §5.

The full per-screen table is in [`../INPUT.md`](../INPUT.md). The pause menu reads the menu actions (LEFT / RIGHT YES / NO, OK, BACK
resumes).

## 2. Race (bindable)

| Action | Keyboard | Pad |
|---|---|---|
| Steer | Left, Right | d-pad, stick (axis) |
| Gas / brake | Up, Down | A, B; ZR / ZL (axes) |
| Shift up | X | R, d-pad up |
| Shift down | Z | L, d-pad down |
| Camera | C, Tab | Y, `-` |
| Transmission AT / MT | T | none |
| Pause | P, Esc | `+` |
| Quit (twice within 2 s) | F10 | none |
| Headlight flash | L | X |

One Joy-Con held sideways (Switch): its `+` or `-` is the pause and its stick press the camera (`nx_code()` in `platform/switch/main_switch.c`).

The right stick's four directions (`BP_RSTICK_LEFT` .. `_DOWN`) can be bound in both lists and are bound to nothing by default. The Free Cam
and the CAR VIEWER read the stick itself.

## 3. Fixed keys (not bindable, fire in every context)

| Key | Does | Note |
|---|---|---|
| F3, F4, F5 | input readout, physics panel, steering filter panel | |
| F9 | log world coords / yaw | |
| F11, Alt+Enter | window / fullscreen | |
| V | cycle camera distance in a race | |
| B | stationary cinematic cam | the pad does it with `-` (`app.c`, `BP_BACK`) |
| R | reset the car to the road in Open Roam | |
| Ctrl+A / C / X / V | select, copy, cut, paste on the online join screen's field | right click pastes |
| `-` (pad Back) in a race | cinematic cam toggle | **also the bound camera key** |

## 4. Free Cam

Keyboard (`fc_key_of` in `platform/sdl2/main_sdl.c`): W A S D fly, E / Q up / down, arrows look, Shift fast, Z / C tilt, `+` / `-` zoom,
F next camera, Shift + F next group, O SETTINGS (then the arrows and Enter), K the camera's own button, Space scene (freeze / run), G AUTO DRIVE (in a replay its speed), H hide the UI, Backspace reset, **Tab** exit,
`[` `]` scrub the replay, in a race of several cars the previous / next car (spectator, NPC Versus), G for a spectator: race HUD / cameras, Home start, P photo, R record.
While the Free Cam is up, these also reach the bindings (Space and Backspace are menu keys, Tab / C the camera).

Pad (`freecam_button`): L / R zoom (both: SETTINGS), ZL / ZR down / up (held; both: the camera's own button), d-pad left / right tilt (held; in a replay scrub; in a race of several cars
the previous / next car, with L stick held tilt), d-pad up / down speed (in a replay its speed, for a spectator race HUD / cameras), A scene, X the cameras' row,
Y hide, B exit, `+` photo, `-` record, L stick fast (held), R stick reset. With the row or SETTINGS open the d-pad, A and B belong to it.

## 5. Touch and mouse

Touch keys are the HUD layout (`MENU_LAYOUT`, `docs/features/`): pedals, steering, shift, camera, pause. Menu pills and keys need a
hit box (`ch_hit`) and the same action as a key. The mouse: left click is a tap; right-drag looks in the Free Cam.

The test version's pages ([`TEST_VERSION.md`](TEST_VERSION.md)) take the menu keys of section 1. While a test runs by itself, PAUSE, START, BACK or a tap ends it; nothing else is heard.
A test by hand is the usual game; L3 + R3 held, or the line at the bottom held outside of driving, brings up its question.

## Free-ish keys (nothing uses them)

Keyboard letters used by nobody in menus or race: **J, K, M, N, O, U, Y** and the number row; F1, F2, F6, F7, F8, F10 (check the
platform: F1 and F10 are claimed by some desktops). On the pad only the right stick's directions are free, and a player may have
bound them: every button is bound in the menus or the race, so a new pad action must be a chord (hold a bumper) or live in a menu screen only. Before using one, grep for it:
`grep -n "SDLK_<key>" platform/sdl2/main_sdl.c src/*.c`.
