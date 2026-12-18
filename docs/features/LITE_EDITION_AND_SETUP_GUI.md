# `Fura3DXPlus Lite` & Cross-Platform Setup GUI (`v1.3.0+`)

**Status:** **Implemented & Verified** (Linux, Windows, Nintendo Switch `deko3d`, Android `arm64-v8a` Vulkan, plus native Rust `eframe`/`egui` Setup GUI)

---

## 1. `Fura3DXPlus Lite` (`-DFURA_LITE` / `--edition lite`)

**Fura3DXPlus Lite** is a 100% vanilla **Super3DX+ v1.2.3** build flavor compiled directly from the same repository via `-DFURA_LITE`. It keeps **every** hardware port, graphics backend, stability fix, and crossplay/ZeroTier networking fix while excluding all custom modes, cameras, Lab, Open Free Roam, Custom Maps, AI/Split-Screen, Custom BGM, and `.F3DLC` DLC systems.

### Feature Boundary

| Included in **Lite** | Excluded in **Lite** (Full-Only) |
|---|---|
| Upstream **Super3DX+ v1.2.3** (Story, TA, 10-Outrun, LAN/Online VS, Free Drive, Gemballa, Neon Glow, Roof/Bumper smooth cam + 60 Hz shake, async log) | **Experimental Lab** (`MENU_LAB`, `lab_cfg`) |
| **Nintendo Switch 1 `deko3d` (`dkgl`)** + coalescing VRAM allocator + `clkrst` boost + HD Rumble + **`PAIR CONTROLLERS`** + safe `.tmp` saves | **Open Free Roam & Custom `.F3DLC` Maps** (`MENU_FREEROAM`, `src/collide.c`, `car_cmap_*`) |
| **Android `arm64-v8a` Vulkan** (`vkgl.c` reflection flash fix) + GLES3 + AAudio + native software keyboard + `--embed` / `--no-embed` APK builder *(upstream vanilla touch controls)* | **DLC System & Custom BGM** (`MENU_DLC`, `src/dlc.c`, `CUSTOM MUSIC`, DLC BGM packs) |
| **Cross-Platform Netcode & ZeroTier Fixes:** Switch `zerotier-nx` dual-socket hosting + `ztnx:ctl` IPC, `lan_peers.txt`, `yt::CBranch` deadlock fix, `vs_server.py` sync, PC IP typing/`Ctrl+V` | **Local Split-Screen (2P–4P), Android Tabletop, & Tactical AI** (`MENU_LOCAL_SETUP`, `MENU_NPC_VS`, `VS_AI`, `src/ai.c`) |
| **Shared `output/data/`** (zero reconversion; reuses Full's cached `phys_rc.o` for ~5–10s rebuilds!) | **Custom Cameras** (`Hood`, `Dynamic Chase`, `Action`, `Mounted`, `Drift`, `Drone`), `CAMERA DISTANCE` (`V`), `Stationary Cinematic Cam` (`B`/`SELECT`) |

### Side-by-Side Install Identity (Coexists Cleanly with Full)

| Platform | Full | Lite |
|---|---|---|
| **Staged Output Dir** | `output/{linux,windows,macos,switch,android}/` | `output/lite/{linux,windows,macos,switch,android}/` |
| **Desktop Executable** | `Fura3DXPlus` / `Fura3DXPlus.exe` | `Fura3DXPlusLite` / `Fura3DXPlusLite.exe` |
| **Switch Binary & Folder** | `sdmc:/switch/Fura3DXPlus/Fura3DXPlus.nro` | `sdmc:/switch/Fura3DXPlusLite/Fura3DXPlusLite.nro` |
| **Switch Title ID (NACP)** | `0100F4A03D000000` | `0100F4A03D000001` |
| **Android Package ID** | `com.furahan.fura3dxplus` | `com.furahan.fura3dxplus.lite` |

### Building Lite via CLI

```bash
# Build Lite for all host-available platforms (reusing shared output/data/ and cached phys_rc.o)
python3 setup.py --mode build --edition lite --platforms linux,windows,switch,android --no-embed -y

# Individual build.py commands
python3 build.py exe --target linux --lite && python3 build.py package --target linux --lite
python3 build.py switch --lite
python3 build.py android --lite --no-embed
```

---

## 2. Cross-Platform Rust Setup GUI (`tools/setup_gui/`)

A lightweight native desktop application (**~5.4 MB** standalone binary built with Rust **`eframe`/`egui`** + **`rfd`**) that renders an identical dark-arcade setup experience across **Linux, Windows, and macOS** while delegating all conversion and build logic to `setup.py` (single source of truth, zero duplicated logic, CLI `./setup.sh --cli` / `setup.bat --cli` always works as fallback).

### Key Features
- **Edition Switcher:** Toggle between **FULL** and **LITE** at any time; live `Built` badges update immediately for `output/` vs. `output/lite/`.
- **Smart One-Button Primary CTA:** Automatically adapts between `CONVERT DATA & BUILD` (first run) and `BUILD SELECTED PLATFORMS` (when `output/data/` is already ready, collapsing Card 1 to a green summary pill).
- **Native File/Folder Pickers + Drag-and-Drop:** Drop an arcade dump folder or Switch icon image anywhere onto the window.
- **Context-Sensitive Platform Controls:** Switch icon selector (`Default FDX` / `Custom`) and Android APK toggles (`--embed` / `--no-embed`, `Vulkan` / `GLES3`) appear only when those platforms are selected.
- **Structured Live Progress & Log Drawer:** Parses `[FURA_STEP i/n] ...` markers from `setup.py` (`FURA_GUI=1`), streams live color-coded logs into a collapsible drawer (auto-expands on failure), with one-click `Cancel`, `Copy Log`, and `Open output/`.

### Building the Setup GUI

```bash
cargo build --release --manifest-path tools/setup_gui/Cargo.toml
cp tools/setup_gui/target/release/Fura3DXPlus-Setup output/Fura3DXPlus-Setup
```

Once present in `./`, `output/`, or `tools/setup_gui/target/release/`, running `./setup.sh` (Linux/macOS) or double-clicking `setup.bat` (Windows) launches the GUI automatically; pass `--cli` or any `--mode` arguments to run in terminal mode.
