# Fura DLC Kit — creator tools for `.F3DLC` packs (planned)

**Status: Implemented** (roadmap `v1.3.5`, unreleased). Built and tested on Linux. §2 onwards is the original design.

## 0. What is built

```bash
cargo build --release -p dlc_kit      # target/release/f3dlc and Fura3DXPlus-DLC-Kit
```

A new track without Python: `f3dlc new track my_track` → `f3dlc import road.glb my_track` → drag the gates in the GUI → `f3dlc pack my_track`.

- **CLI:** `f3dlc new <map|track|course|bgm> <id>`, `import`, `validate`, `pack`, `unpack`, `wpk info`. `validate` names the manifest key that is wrong (`track.gates[3].pos: below the ground`).
- **`import <mesh.glb|obj> <pack>`** writes `map.wpk`, `map.wcl` and `minimap.png` and points the manifest at them (`--chunk`, `--cell` in metres). It replaces the design's `wpk build` / `wcl build` / `minimap`. [`src/mesh.rs`](../../tools/dlc_kit/src/mesh.rs) ports `tools/pack_custom_map.py`: `.wpk` and `.wcl` are byte for byte the same (`tests/python_parity.rs`; JPEG textures may differ by a shade between decoders, and the minimap's edge pixels differ). **Change both together.** The Python packers stay for the samples (`--make-sample`) and the Blender exporters.
- **BGM packs:** add `.ogg` / `.flac` / `.mp3` / `.wav` files in the GUI, rename, reorder, remove. The game has no loop points, so there are none to set.
- **GUI** (`Fura3DXPlus-DLC-Kit [folder]`): a form for every manifest key, live checks, and a top-down view over `minimap.png` where spawns and gates are dragged (their height follows the ground), turned by the arrow tip, added and deleted. **+ fog** adds the fog keys to a map. **Import mesh** builds the road from a `.glb` / `.obj`. Tier A's `start_m` / `length_m` are edited in the form.
- **Test in game:** saves, then starts the game at the map or course with `MT3DX_DLC_DIR` pointing at a temporary copy of only this pack. The real `dlc/` folder is not touched. Press START at the title.
- **Blender:** `tools/blender_export_f3course.py` (Empties `GATE_0…n`, local +Y = driving direction; see its header).
- **Code:** [`tools/dlc_kit/`](../../tools/dlc_kit/) (`src/lib.rs` formats and checks, `src/bin/f3dlc.rs`, `src/bin/gui.rs`), in the root Cargo workspace with the Setup GUI. `cargo test -p dlc_kit`.

## 1. The question

Should Fura3DXPlus get a **full editor** (a level editor for tracks, maps and routes) or **tools** that pack, check and inspect DLC, so people can build their own? And in which language, for Linux and Windows desktops?

## 2. Decision

**Tools first, with a light GUI on top. No full 3D editor. Language: Rust.**

### Why not a full editor
- Maps and tracks are modelled in a 3D tool. Blender already does that better than we could, and `tools/blender_export_f3map.py` (and the planned `blender_export_f3course.py`) already feed the packers. An editor of our own would be years of work that duplicates Blender.
- What creators actually cannot do today is the **non-modelling part**: set spawns, a route's spline, checkpoints and the minimap bounds, write `manifest.json` by hand, pack a `.wpk` / `.wcl` correctly, and find out why a pack does not load. That is what the kit covers.
- A 2D top-down editor for that data (placing points over the minimap) is small, and it is the part a Blender add-on does badly.

### Why Rust
- Already in the repo: `tools/setup_gui/` is a Rust `eframe` / `egui` app with a working release profile (`opt-level = "z"`, LTO, stripped).
- One static executable per OS: no Python, `numpy`, `Pillow` or Blender needed just to pack. Today's `tools/pack_custom_map.py` needs all three, which is the main reason it is hard to hand to a non-developer.
- Cross-compiles for Linux and Windows from one toolchain (macOS comes free), and a binary can be attached to a release.
- Binary formats (`WPK2`, `WCL2`, ZIP) are exactly what Rust is good at, and a parser bug fails loudly instead of writing a pack that crashes the game.
- Considered and rejected: **Python** (needs an interpreter and packages on the creator's machine), **C** (the engine's language, but no GUI story and the same dependency pain), **web / Electron** (a browser app cannot easily write files next to the game, and Electron is the opposite of "easy to run anywhere").

## 3. Shape

One Cargo workspace member, `tools/dlc_kit/`, sharing the workspace and the release profile with `tools/setup_gui/`:

```text
tools/dlc_kit/
├── src/lib.rs          # formats: manifest, wpk, wcl, f3dlc (zip), minimap
├── src/bin/f3dlc.rs    # the CLI
└── src/bin/gui.rs      # Fura3DXPlus-DLC-Kit (eframe/egui), a front end over the same lib
```

### CLI (`f3dlc`)

| Command | What it does |
|---|---|
| `f3dlc pack <dir> [-o pack.F3DLC]` | Zip a pack folder, after `validate`. |
| `f3dlc unpack <pack.F3DLC> <dir>` | The reverse. |
| `f3dlc validate <pack>` | Checks the manifest against the pack type, that every file it names exists, that the `WPK2` / `WCL2` headers and bounds are sane, that spawns are over ground, that sizes are within the platform's limits (Switch memory, `MAX_TEX`). Errors point at the manifest key. |
| `f3dlc wpk info <file.wpk>` | Lists meshes, textures, chunks and bounds of a `.wpk` (the engine's own, a DLC's, or an arcade one the user converted). |
| `f3dlc wpk build <in.glb\|obj> -o map.wpk` | Mesh to `WPK2`, as `pack_custom_map.py` does. |
| `f3dlc wcl build <in.glb\|obj> -o map.wcl` | Collision from the mesh, with the same normal-based ground / wall / surface split. |
| `f3dlc minimap <pack>` | Renders the top-down `minimap.png` and fills `minimap_bounds`. |
| `f3dlc new <map\|course\|bgm> <id>` | A pack folder with a valid starter `manifest.json`. |

### GUI

- Open a pack folder or `.F3DLC`, show the `validate` result live.
- A manifest form (no hand-edited JSON), with the fields and ranges of each pack type.
- A **2D top-down editor** over the minimap: drag spawns (with yaw), route splines, checkpoints and splits, the map's kill height and minimap bounds. Writes straight into `manifest.json` / the route file.
- A "test in game" button: copy the pack into the game's `dlc/` folder and start the game (`MT3DX_FR_MAP` for a map) so a change is one click from being driven.
- Later: a simple orbit preview of the mesh (`egui` + `glow`), BGM pack builder (drag in `.ogg` / `.flac` / `.mp3` / `.wav` files, set loop points).

## 4. Formats it must handle

| Format | Defined in | Kit's job |
|---|---|---|
| `.F3DLC` / unpacked `dlc/<id>/` | [`DLC_SYSTEM.md`](DLC_SYSTEM.md) | pack, unpack, validate |
| `manifest.json` | [`DLC_SYSTEM.md`](DLC_SYSTEM.md) §3, [`OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](OPEN_FREEROAM_AND_CUSTOM_MAPS.md) | form editor, schema per pack type |
| `WPK2` (`map.wpk`, scenery, sky) | `src/render.h` (`wpk_*`), [`OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](OPEN_FREEROAM_AND_CUSTOM_MAPS.md) §3 | read, inspect, build |
| `WCL2` (`map.wcl`) | `src/collide.h`, same doc §2 | build, validate |
| Route / track data (the manifest's `track` gates, `v1.3.3`) | [`CUSTOM_COURSES.md`](CUSTOM_COURSES.md) | gate editor, validate |
| BGM packs | [`CUSTOM_BGM.md`](CUSTOM_BGM.md) | builder, validate |
| Story packs, cars (`v1.4` / `v1.5`) | later | each phase adds its pack type here |

## 5. Plan

1. **Reference first.** `tools/pack_custom_map.py` and `pack_custom_course.py` stay the format reference. The Rust port must produce **byte-identical** `WPK2` / `WCL2` for the same input, checked against the Python output in a test.
2. **`v1.3.5` MVP:** `lib` + `f3dlc` (`pack`, `unpack`, `validate`, `new`, `wpk info`, `wpk build`, `wcl build`, `minimap`), and the GUI's pack browser, validator and manifest form.
3. **Then:** the 2D point editor, "test in game", and the BGM builder.
4. When the port matches, the Python packers become thin wrappers over `f3dlc` (or are removed) and `docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md`'s authoring section points at the kit.
5. The kit is **not** part of the game and not part of Lite. It ships as a separate download next to the Setup GUI.

## 6. Open questions

- Whether the `.glb` / `.obj` importers live in the kit (the Rust `gltf` and `tobj` crates would do) or stay in Blender-side scripts only.
- How to validate against arcade-derived `.wpk` files without the kit ever shipping or reading copyrighted data: `wpk info` only parses a file the user already has.
- Signing / versioning of the manifest schema, so a kit older than the game warns instead of writing an out-of-date pack.
