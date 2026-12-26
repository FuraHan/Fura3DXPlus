# Release and commit-splitting steps

**Branches:** work on `main`. A sync or a big feature gets a short-lived branch, merged into `main` (fast-forward) and deleted.

**Old commits:** never `git switch` this checkout to `0f2accf` or older. Those still track files that are local now (agent files and notes), so git overwrites the local copies without asking. Use `git worktree add` or `git archive`. To move `main` forward without a switch: `git branch -f main <commit>` after `git merge-base --is-ancestor main <commit>`.

Read this before a release bump or when splitting one file across commits.

- Release bump = `chore(release): ...` plus an annotated tag `vX.Y.Z` ("Fura3DXPlus vX.Y.Z: ..."). **Never move or re-push a published tag.** When the user asks for the push: `git push origin main vX.Y.Z`, each tag by name, never `--tags` (`upstream/v*` are upstream's). Before it, `git ls-files -ci --exclude-standard` must list no agent file. Version strings to bump:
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
