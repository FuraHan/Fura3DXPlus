# Release and commit-splitting steps

**Branches:** work on `main`. A sync or a big feature gets a short-lived branch, merged into `main` (fast-forward) and deleted.

**Old commits:** never `git switch` this checkout to `0f2accf` or older. Those still track files that are local now (agent files and notes), so git overwrites the local copies without asking. Use `git worktree add` or `git archive`. To move `main` forward without a switch: `git branch -f main <commit>` after `git merge-base --is-ancestor main <commit>`.

Read this before a release bump or when splitting one file across commits.

**GitHub release:** pushing a tag `vX.Y.Z` publishes one by itself (`.github/workflows/release.yml`, about 10 minutes): a setup package for Windows, Linux and macOS, with the text of `tools/release_notes.py` (the download table and this version's part of `CHANGELOG_FURA.md`). It stops before anything is public when a version string below is old, the change log has no section for the tag, an ignored file is tracked, or a build fails.

- After a sync from upstream and before the tag: `python3 tools/test/check_setup.py` says whether `setup.py` still fits `build.py`, and `python3 tools/test/check_core.py` whether data that is up to date is still seen as such. The workflow runs both, and the Setup app's tests (`tools/test/dumps_test.py` too).
- After a change to `setup-termux.sh`, `tools/setup_termux.py` or `tools/setupkit.py`: `.super3dx/venv/bin/python tools/test/termux_test.py` plays the phone's setup on Linux, 10 seconds. The workflow does not run it.
- Before the tag: `python3 tools/release_notes.py vX.Y.Z` shows the text and every place with another version.
- To try it without a release: `gh workflow run release.yml --ref main` makes a draft called `test-N` that only you see. Look at it, then delete it: `gh release delete test-N`. Never publish it, that would make a tag of that name.
- Every installed Setup app offers a published release to its user (`tools/updater.py`). Keep the names of the packages (`-windows-x64.zip`, `-linux-x64.tar.gz`, `-macos-universal.tar.gz`), or older apps no longer find them.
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
