# Modded cars (car packs)

**Status:** works (`v1.8.0`), Full edition only. Tried by hand on a Switch, own gears and characters too. On an Android phone only the car select, the engine sound and the sliding cars were tried, everything else by script on Linux.

A car pack is a `.F3DLC` file with one car: its model, paints, name, badge, engine sound and dials. It stands in the car select beside the arcade's cars.

Make one from an Assetto Corsa mod with the [Fura3DXPlus Car Converter](https://github.com/FuraHan/Fura3DXPlus-CarConverter), a program with a window for Windows, Linux and Android. The `.kn5` layout and more came from the work of kaiffu ([credits](../../NOTICE.md)). Share only packs of mods whose makers allow it: a pack holds the mod's model, pictures and sound.

## 1. For players

- **Install:** `EXTRAS > DLC MANAGER > IMPORT .F3DLC FILES` on PC and Android, many files at once. On any platform, a pack in the [DLC folder](DLC_SYSTEM.md#1-where-packs-live) is there after `RELOAD` or at the next start. No restart is needed.
- **Choose it:** each manufacturer of a pack has its own button to the right of the arcade's. The row slides, by touch too.
- **Colours:** the mod's paints. If all of its paint is on one picture, a livery of [`EXTRAS > MODS`](MODS.md) can go on it. Otherwise the page says that it cannot.
- **Driving:** the car drives as one of the arcade's, its base car, and wears no dress-up parts. The number of its gears is shown as in the newer Wangan games: a car with 8 gears shows 3 to 8.
- **Its card** stays in the save when the pack is removed, and works again when the pack is back.
- **How many:** as many packs as you like can be installed. All of them are there at once, up to 1,000 cars. With more than that, the cars in your garages come first and then the others by manufacturer and name; the DLC Manager says how many were left out. Switching a pack off only hides its car.
- **Memory:** a car takes up to 30 MB. The game keeps those near the car you are looking at and lets go of the others, so a large collection needs no more memory than a small one. On a slow device a car you move to quickly may take a moment to appear.

### `GEARS`: as many as the mod has
In NPC Versus, Local Multi, time attack and free driving a modded car can use its real number of gears, 1 to 10. `ARCADE` is the default. The car stays as fast as with the arcade's gears: on 4 courses, with 2 cars, 3 tunings and 1 to 10 gears, the times were within 0.9 % of each other.

Time attack keeps such runs in a ranking of their own (`OWN GEARS`). They win no title and are not sent online. Story, 10 outrun, Ghost Battle, LAN and online always use the arcade's gears.

### Versus
Every pack has an ID, shown in the DLC Manager (`ID 3F9A-21C7`). It comes from the mod's model file. Players who have the same mod see each other's car, whatever they named it. Anyone without the mod, on `v1.7.3` or on Lite sees the base car.

Packs made by a converter from before 2026-12-31 have no ID. For those, both need the same folder name.

### Characters
A pack can hold a character who runs. They walk below 40 km/h, jog below 120 and run above. Their footsteps take the place of the engine, and they have no dials.

## 2. The pack

`manifest.json` with `"type": "car"`, and these fields beside the usual ones ([`DLC_SYSTEM.md`](DLC_SYSTEM.md#3-manifestjson)):

| Field | What it is |
|---|---|
| `car_model` | the model, a `.wpk` |
| `car_pictures` | the menus' and the dials' pictures (`names.bin`; the numbers are at the top of [`src/cardlc.c`](../../src/cardlc.c)) |
| `car_sound` | the engine's loops (`sound.bin`), or the footsteps. Without it the base car's engine is heard |
| `car_maker` | the manufacturer's name. Cars with the same name share a button |
| `car_base` | the car it drives as, by its model's name (`nis_R35`) |
| `car_colors` | how many paints the model has |
| `car_source` | the mod's ID, 16 hex digits: the start of the SHA-256 of its biggest `.kn5` |
| `car_rpm`, `car_gears` | idle and rev limit, number of gears |
| `car_dial` | the dials: up to 8 parts, each a picture, lamp, needle, bar, bow, digits or unit. `"none"`: no dials. Without it, the base car's |

A damaged pack is left out, with the reason in `log.txt`.

## 3. How it works

| File | What it does |
|---|---|
| [`src/cardlc.c`](../../src/cardlc.c), [`src/cardlc.h`](../../src/cardlc.h) | The packs as one more page of the arcade's car table. Include `cardlc.h` in place of `cardb.h` |
| [`src/ownsound.h`](../../src/ownsound.h) | The pack's engine: loops by engine speed and gas, backfires, footsteps |
| [`src/owngears.h`](../../src/owngears.h) | 1 to 10 gears on the arcade's gearbox. Test: [`test/owngears_test.c`](../../test/owngears_test.c) |
| [`src/dlc.c`](../../src/dlc.c) | Reads the manifest (`parse_gauge()` for the dials) and imports one pack a frame |
| [`src/hud.c`](../../src/hud.c) | `own_meter()` turns the pack's dials into a row of the arcade's dial table, so every view, split screen and the touch layout show them |
| [`src/app.c`](../../src/app.c) | `car_packs_watch()` takes up new packs while the game runs. `run_step()` picks a character's walk, jog or run |

- **Physics:** nothing in the recompiled code changes. The base car's handling and hitbox are used.
- **Own gears:** the arcade's table has room for 6 gears, but its gearbox reads only the ratio of the gear that is in. So two of the places take turns for the real gear. First and last gear are the base car's, the ones between lie on its curve. The engine is scaled so that each gear pulls as the base car's does at that speed.
- **Characters** are 73 still models: one standing, 24 each for a step of the walk, the jog and the run. No bones and no new shader.
- **For ports:** `src/cardlc.c` must be in the list of sources. Lite leaves everything out (`#ifndef FURA_LITE`).

## 4. Not there yet

- A car's own handling, hitbox or tyres.
- Dress-up parts, neon colours of its own and the mod's dashboard.
- Own gears in a versus against other machines.
- Bends, blends between two ways of running, and voices for characters.
