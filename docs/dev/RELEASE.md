# Release and commit-splitting steps

**Branches:** work on `main`. A sync or a big feature gets a short-lived branch, merged into `main` (fast-forward) and deleted.

**Old commits:** never `git switch` this checkout to `0f2accf` or older. Those still track files that are local now (agent files and notes), so git overwrites the local copies without asking. Use `git worktree add` or `git archive`. To move `main` forward without a switch: `git branch -f main <commit>` after `git merge-base --is-ancestor main <commit>`.

Read this before a release bump or when splitting one file across commits.

**GitHub release:** pushing a tag `vX.Y.Z` publishes one by itself (`.github/workflows/release.yml`): the text of `tools/release_notes.py` (how to get it, and this version's part of `CHANGELOG_FURA.md`) with GitHub's own source code archives. Nothing else is attached. It stops before anything is public when a version string below is old, the change log has no section for the tag, an ignored file is tracked, or the Setup app's programs are older than their source.

**The Setup app's programs** (`setup-gui.exe`, `setup-gui-linux`, `setup-gui-macos`) are in git, about 17 MB together. Build them again only after a change to `tools/setup_gui/src/`, its fonts, its `Cargo.toml` or the root `Cargo.toml` / `Cargo.lock`: every new set stays in the history. A version bump alone needs none, because the app reads its version when it starts. `python3 tools/test/check_app.py` says whether they are current.

1. Push `main`, then `gh workflow run release.yml --ref main`. A run by hand only builds and tests; it makes no release.
2. `gh run download <run id> --dir <empty folder>`, then copy `setup-gui*` out of its folders into the main folder and `stamp.txt` into `tools/setup_gui/`.
3. `chmod +x setup-gui-linux setup-gui-macos setup-gui.exe`, then `python3 tools/test/check_app.py`, and commit.

- After a sync from upstream and before the tag: `python3 tools/test/check_setup.py` says whether `setup.py` still fits `build.py`, and `python3 tools/test/check_core.py` whether data that is up to date is still seen as such. The workflow runs both, and the Setup app's tests (`tools/test/dumps_test.py` too).
- After a change to `setup-termux.sh`, `tools/setup_termux.py` or `tools/setupkit.py`: `.super3dx/venv/bin/python tools/test/termux_test.py` plays the phone's setup on Linux, 10 seconds. The workflow does not run it.
- Before the tag: `python3 tools/release_notes.py vX.Y.Z` shows the text and every place with another version.
- Every setup offers a published release to its user and takes its source code archive (`tools/updater.py`). Keep the names of the three programs, or an app that has just updated cannot start the new one.
- Tags up to `v1.7.1` have no workflow in them: pushing those makes no release.
- **Finished games are never attached.** They hold code and tables made from the arcade's `main`, and the public repository cannot build them.

- Release bump = `chore(release): ...` plus an annotated tag `vX.Y.Z` ("Fura3DXPlus vX.Y.Z: ..."). **Never move or re-push a published tag.** When the user asks for the push: `git push origin main vX.Y.Z`, each tag by name, never `--tags` (`upstream/v*` are upstream's). Before it, `git ls-files -ci --exclude-standard` must list no agent file. Version strings to bump:
  - `src/menu.h` `PORT_VERSION`
  - `platform/switch/Makefile` `APP_VERSION`
  - `platform/switch/build_switch.py`
  - the macOS plist in `build.py`
  - `tools/setup_gui/Cargo.toml` + the root `Cargo.lock` (the phone script reads the version from the first)
  - the README badge
  - `docs/fura/ROADMAP.md` + `CHANGELOG_FURA.md`
  - `VERSION_CODE` / `VERSION_NAME` in `platform/android/build_apk.py`, then `build_apk.py --make-prebuilt` (the prebuilt stamp holds the version)
- When one file mixes features, split it by hunk:
  - Feed `git diff FILE` through a filter into `git apply --cached --recount -`.
  - Keep any hunk that is only a lone `#endif` / `#else` in the same commit as its `#ifdef`, and check that the `#if` / `#endif` counts of the staged diff balance.
