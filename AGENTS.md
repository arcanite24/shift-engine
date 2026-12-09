# Shift Engine — Repository Agent & Contributor Rules

All contributors and AI agents working in `shift-engine` MUST follow these rules.

## 1. Hard C++20 Code Quality Ceilings

Enforced mechanically by `tools/check-code-quality.py` (in-turn PostToolUse hook, pre-commit, pre-push, and CI):

- **Implementation files (`.cpp`, `.mm`)**: `<= 750 LOC` (`<= 800 LOC` in `tests/`); soft warning at `600 LOC`.
- **Header files (`.h`, `.hpp`, `.inl`)**: `<= 400 LOC` (exempts `generated_files` carrying `// Auto-generated`).
- **Functions & methods**: `<= 120 LOC` from signature start to closing `}`.
- **Capture-all lambdas (`[&]` / `[=]`)**: `<= 30 LOC`; extract larger closures into named structs/methods.
- **Control-flow nesting depth**: `<= 5` nested `if`/`for`/`while`/`switch`/`try`/`catch` blocks; use early returns.
- **Header includes & layering**: `<= 15` `#include`s per header; no `../` relative includes; no `<SDL3/*>`, `<vulkan/*>`, `<volk.h>`, `<d3d12.h>`, or `<windows.h>` in `libs/*/include/**` (except `libs/rhi`).
- **Header guards**: `#pragma once` required on all headers (except C99 ABI headers in `c_abi_headers`).
- **Memory, errors & tags**: `0` new raw `new`/`delete` (use RAII/`std::unique_ptr`; placement `new (...)` is allowed), `0` uncommented empty `catch (...) {}`, and `0` bare `TODO`/`FIXME`/`HACK`/`XXX` (require `TODO(ISSUE-ID): explanation`).

## 2. Monolith Zero-Growth, Title-Glue Ratchet & Anti-Tamper (`Q018`–`Q020`)

- Existing oversized files are frozen at their exact current ceilings in `config/code-quality-baseline.json` with **+0 lines tolerance**.
- **Never add +1 line** to any baselined monolith (`sfx_engine.cpp`, `launcher_core.cpp`, `drive_*.cpp`, etc.). Extract new features into a focused `<750 LOC` translation unit under `apps/carview/{render,audio,fmv,ui,screens,runtime}/` or `libs/*/` and register it in `CMakeLists.txt` (`Q015` enforces title-agnostic shared engine subdirs; `Q017` blocks new flat files in `apps/carview/`).
- **Never edit `config/code-quality-baseline.json` or `config/parity-guardrails.json` upward**, add files to them, or lower strict parity floors — `--verify-baseline` rejects any weakening. When a refactor shrinks a baselined file or deletes FH2 glue, run `python tools/check-code-quality.py --tighten` and commit the tightened baseline/guardrails.
- **`Q018` — Strict 1:1 Parity Gate Floors & Slice Freeze:** Never lower any threshold in `config/parity/*.xpad.json`, and NEVER add new FH2 slices (`slice7+`) while `parity/fh2/scorecard.json` is not `overall_gates_passed: true` (`TIER2_ELIGIBLE`). Follow the active subsystem-first roadmap in `docs/backlog/FH2_1TO1_ENGINE_REFACTOR_AND_ORACLE_PARITY.md`.
- **`Q019` — FH2 Title-Glue Freeze & Shrink-Only Ratchet:** `apps/carview/titles/fh2/` is hard-frozen (`forbid_new_files: true`, shrink-only total LOC cap in `config/parity-guardrails.json`); `games/fh2/` is LOC-capped shrink-only. **Retire-Before-Build:** build real features in the shared ForzaTech core (`libs/*/` and `apps/carview/{render,audio,fmv,ui,screens,runtime}/`) and delete the duplicated FH2 glue as each shared subsystem comes online.
- **`Q020` — Zero Slice-Overfitting, Fake Sleep Timers, or Sine-Wave Audio:** Never reference `.xpad.json` or `slice[0-9]_`/`fh2:slice[0-9]` inside non-test engine C++ (code or comments), never add fake `k*LoadSec`/`k*SaveSec` sleep timers synced to test scripts, and never synthesize SFX/stingers with `std::sin`/`sinf` oscillators instead of playing real retail FMOD `.fev`/`.fsb` cues.

## 3. Shared Tier-0 Utilities (`libs/core`)

- Do not write file-local clones of ASCII string or file-reading helpers (`Q013` blocks new duplicates).
- Reuse `shift/core/string_utils.h` (`lower_ascii`, `upper_ascii`, `trim_ascii`, `iequals_ascii`, `istarts_with_ascii`, `iends_with_ascii`, `icontains_ascii`, `json_escape`, `strip_xml_comments`) and `shift/core/io_utils.h` (`read_binary_file`, `read_text_file`).

## 4. Build, Formatting, Hooks & Static Analysis

- **Fast incremental Windows builds**: Use `.\tools\fast-build.ps1` (skips CMake reconfigure, auto-loads MSVC x64 `VsDevCmd.bat`, defaults to `-Jobs 10` to build fast without choking the machine). Reserve `.\tools\build-windows.ps1` for initial configure or `-Clean` / `-NoLtcg` reconfigures:
  ```powershell
  .\tools\fast-build.ps1 -Target carview -Jobs 10
  .\tools\fast-build.ps1 -Target fh2_flow_controller_tests -Test -TestRegex "fh2_flow" -Jobs 10
  .\tools\fast-build.ps1 -Test -Jobs 10
  ```
- Activate local hooks once per clone: `python tools/install-hooks.py`.
- Match `.clang-format` (Google C++20, 120 columns, 2-space indent, left-aligned pointers) on all new files and modified lines:
  ```sh
  python tools/check-code-quality.py --self-test --ci --verify-baseline origin/main
  python tools/check-clang-format.py --staged
  python tools/run-clang-tidy-diff.py --build-dir build --base HEAD~1
  ```

## 5. Architecture Convergence, FH1-First Shared Core Extraction & Per-Title Boundaries

- `shift-engine` is a single converged multi-game racing engine shared across **FH1, FH2, FM3, FM4, and Demo Arcade**.
- **FH1 Reference-First & Shared Core Extraction (Mandatory):** FH2 (Xbox 360) is the same ForzaTech 360 architecture as FH1 (`gamedb.slt` is a strict superset of all 221 FH1 tables; `.carbin`, `.xds`, `.bix`, `HEXY`, `FPVS 0x32/0x33`, Anark UI4, `FEV1`/`FSB4`, `TimeOfDay`, `PostProcessingZones`, `MapProfile*.xml`, `surfacetypes.xml`, `OWT`). ALWAYS inspect FH1's proven working reference implementation (`apps/carview/{drive_*,showroom_*,map_view,upgrade_shop,hub_scene,race_view,game_hud_*}.cpp`, `libs/{drive,world,traffic,race,garage,freeroam,cutscene,audio,ui}/`) BEFORE writing or fixing any subsystem. Whenever FH1 or `libs/` already implements a subsystem (`libs/garage/`, `libs/freeroam/src/skills.cpp`, `map_view`, `SfxEngine`, etc.), **wire and unify it into the shared core and DELETE the FH2 duplicate** instead of stacking bespoke FH2 glue.
- Shared racing infrastructure (renderer, audio host/SFX, real WMV9/WMA Pro FMV player, UI4 runtime, core drive/sim/rewind loop, traffic/AI, ToD/lighting) lives strictly under `libs/*/` and `apps/carview/{render,audio,fmv,ui,screens,runtime}/` (`Q015` blocks title-specific branching in shared subdirs; `Q017` blocks new flat files in `apps/carview/`).
- Game-specific content, flows, UI bindings, and career rules live strictly under `games/<title>/` and `apps/carview/titles/<title>/`, dispatched through `ITitleSessionDirector` (`apps/carview/titles/shared/title_director_registry.cpp`).
- SIMD assembly kernels (`libs/*/src/*_neon.S`, `*_x64.S`) must keep scalar C++ reference fallbacks bit-compatible and covered by `asm_kernels_tests`.

## 6. Sub-Agents & Parallel CLI Delegation

- **Proactively parallelize whenever a task splits into 2+ independent workstreams** (implementation across separate files/subsystems, parallel codebase audits, isolated module refactors, unit-test authoring, or parity diagnostics) so work completes significantly faster instead of running everything serially in one thread. Always partition file ownership cleanly so parallel workers never edit the same file concurrently.
- For Antigravity sub-agents (`invoke_subagent`), use `Model: "inherit"` (active Claude subscription) or Gemini sub-agents (`pro` / `flash` as appropriate for task complexity) — both Claude and Gemini sub-agents are approved for parallel delegation.
- Leverage the local **Codex CLI** (`codex exec ...` via `codex.ps1`) in parallel for independent implementation, refactoring, and test-authoring tasks on non-overlapping files, then review, build, and verify all changes through the local quality gates before committing.

## 7. Clean-Room Provenance, White-Box Oracle Parity & Anti-Hallucination Contract

- **Clean-room boundary:** Engine code under `libs/`, `apps/`, `games/`, and `tests/` must be independently written — never paste decompiler output, guest symbols (`sub_82...`), or retail assets (`python tools/check-provenance.py`). Any white-box runtime instrumentation (telemetry, active PVS/prop sets, UI4 scenes, FMOD events) lives strictly on the `lavender-shift` oracle / tooling side, never inside `shift-engine` C++.
- **Subsystem-First, White-Box Oracle Verification (No Blind Guessing):** Follow `docs/backlog/FH2_1TO1_ENGINE_REFACTOR_AND_ORACLE_PARITY.md` (Phases 0–6). Do NOT guess physics, world props, lighting RGB floors, UI layouts, or audio cues from screenshots when `lavender_shift.exe` can emit exact runtime ground truth. Fix one core subsystem at a time and re-run **all 7 existing `.xpad.json` timelines** as a regression suite.
- **Zero self-referential test theater (`Q016` / `Q018`):** Never use `jump_stage`, `trigger_event`, headless-only parity forks, fake sleep timers, or synthetic FMV/audio fallbacks. Drive both live `lavender_shift.exe` (`Local\FH2OraclePad`) and live windowed `carview.exe` with identical pure `.xpad.json` inputs (`python tools/parity/compare-live-session.py --timeline config/parity/<slice>.xpad.json --record-slice`).
- **Anti-Hallucination Reporting Law (MANDATORY):**
  - **NEVER** claim `"PASS"`, `"100%"`, `"complete"`, or `"1:1 parity"` on any slice unless `strict_parity_passed == true` under the non-negotiable floors in `config/parity-guardrails.json` (`MS-SSIM >= 0.75`, `ΔE00 <= 10.0`, `LUFS <= 3.0 dB`, `env_corr >= 0.70`, `oct <= 6.0 dB`). Anything below those floors MUST be reported honestly as **`SMOKE_ONLY (PARITY FAIL — GAPS OPEN)`**.
  - **Mandatory 5-Axis Video Defect Audit:** Whenever inspecting synchronized `side_by_side.mp4` via `read_file`, explicitly report visible mismatches across all 5 axes before claiming any improvement: **(1) World/Festival Props & Layers, (2) Car Spawn & Road Trajectory, (3) Lighting/Materials/Car Paint/Flicker, (4) Anark UI4 Layout/Icons/Loading Screens, (5) Live Audio Mix & Events**.
- Follow the **SPVA** loop (**S**pec -> **P**lan -> **V**erify -> **A**udit): inspect `side_by_side.mp4` and checkpoint PNGs, run temporal flicker detection (`python tools/parity/detect-flicker.py`) on 3D driving changes, regenerate honest scorecards (`python tools/parity/scorecard.py --game fh2`), verify `ctest --test-dir build -LE corpus -j 8 --output-on-failure`, and preserve multi-title (especially FH1) compatibility.

## 8. Commit Messages

Use Conventional Commits: `<type>(optional-scope): <imperative lowercase summary <= 72 chars>` (`feat`, `fix`, `perf`, `refactor`, `test`, `docs`, `build`, `ci`, `chore`; no trailing period). Include a `Tests: <commands/result>` line in the body when validation ran. Never include `Co-Authored-By`, "Generated with", or any AI assistant attribution in commits, PRs, or release notes.
