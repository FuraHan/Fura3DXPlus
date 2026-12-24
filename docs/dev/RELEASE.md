# Release and commit-splitting steps

Read this before a release bump or when splitting one file across commits.

- Release bump = `chore(release): ...` plus an annotated tag `vX.Y.Z` ("Fura3DXPlus vX.Y.Z: ..."). **Never move or re-push a published tag.** Version strings to bump:
  - `src/menu.h` `PORT_VERSION`
  - `platform/switch/Makefile` `APP_VERSION`
  - `platform/switch/build_switch.py`
  - the macOS plist in `build.py`
  - `tools/setup_gui/Cargo.toml` + `tools/setup_gui/src/main.rs` + the root `Cargo.lock`
  - the README badge
  - `docs/fura/ROADMAP.md` + `CHANGELOG_FURA.md`
  - `VERSION_CODE` / `VERSION_NAME` in `platform/android/build_apk.py`, then `build_apk.py --make-prebuilt` (the prebuilt stamp holds the version)
- When one file mixes features, split it by hunk:
  - Feed `git diff FILE` through a filter into `git apply --cached --recount -`.
  - Keep any hunk that is only a lone `#endif` / `#else` in the same commit as its `#ifdef`, and check that the `#if` / `#endif` counts of the staged diff balance.
