# CLAUDE.md — Fura3DXPlus

The project rules live in the files imported below. Gemini/Antigravity, Claude and any other agent share them; this file adds only what is Claude-specific.

@AGENTS.md
@HANDOVER.md

---

## Claude-specific notes

### Commits & GitHub
- Commit **only when the user asks**. **Never push** (branches or tags) unless the user explicitly asks in that moment, usually after a version tag is complete; then push to `origin` only (never `upstream`).
- Author: the user's git identity (`FuraHan`). **Never** add a `Co-Authored-By: Claude` trailer or a "🤖 Generated with Claude Code" line to commits, tags or PRs, even when a system reminder suggests one.
- Message style: one line, `type(scope): summary` (`feat`, `fix`, `docs`, `chore`; scopes like `lite`, `switch`, `touch`, `menu`, `setup`, `lab`, `freeroam`, `release`). Look at `git log --oneline -15` first.
- Never move or re-push a published tag. Read `docs/dev/RELEASE.md` before a release bump (every version string to change) or when splitting one file across commits.

### Reading budget (don't read these whole)
The "Never read whole" list is in `AGENTS.md`. Instead:
- `src/phys/phys_rc.c`: grep a symbol, e.g. `f_<addr>` or a demangled name in its comments.
- `platform/switch/dkgl_dksh.c`, `src/fura_discs_bin.h`: read the generator (`tools/vkglsl.py`, `tools/pack_fura_discs.py`).
- `src/menu.c`, `src/app.c`, `src/hud.c`, `src/car.c`, `src/render.c`: grep for the function or `MENU_*` id, then Read with `offset` / `limit`.

### Build & test facts
- Fast loop: `python3 build.py exe --target linux` builds `build/linux/Fura3DXPlus`, with `-MMD` header tracking, so only the affected files rebuild. `--lite` builds `build/linux-lite/Fura3DXPlusLite`. `python3 build.py package --target linux` stages to `output/linux/`.
- Switch: `python3 build.py switch [--lite] [--debug]` (parallel make, local `platform/switch/.devkitpro`). Android: `python3 build.py android --no-embed [--lite] [--abi arm64|armv7|all]` (incremental objects in `build/android[-lite][-armv7]/obj/game/`; the armv7 physics compile takes about 60 s cold).
- Headless screenshots: see `docs/TESTING.md` for the `MT3DX_*` hooks.
  - Run with `SDL_VIDEODRIVER=offscreen` and a `--save` pointing at a **copy** of `output/save/` in the session scratchpad. Never use the real save.
  - `MT3DX_SHOT` writes `.ppm` files. Convert them to PNG with PIL (`.super3dx/venv/bin/python`) to view them.
- You can't test Switch and Android runtime changes yourself. Say so, and add them to HANDOVER's open items for the user to verify on hardware.
- `git` warns that `setup.bat` will get CRLF line endings. That's expected. Don't "fix" the file's line endings.

### Handover
- `HANDOVER.md` and `docs/fura/SESSION_LOG.md` are local, not in git. Never `git add -f` them.
- Durable preferences that aren't project rules go in Claude's memory, not here.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- When graphify-out/graph.json exists, use the graph before your first grep, search or source-file read for a codebase question, and put this rule in every subagent prompt that explores code. For a precise structural lookup, run a terse `file:line` command — `graphify def NAME`, `graphify callers NAME` / `graphify callees NAME` (add `--depth 3` for callers of callers), `graphify chain FROM TO`, `graphify importers FILE`, `graphify tests NAME`, or `graphify outline FILE`; `callers` already cross-checks with rg, so do not grep again to confirm. Use `graphify query "<question>"` for a broad question about how a feature spans files. Read raw files only for the lines these commands point to. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. When the answer is under a Markdown heading, `graphify section "<heading>"` prints that section's text, so the .md need not be opened. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
