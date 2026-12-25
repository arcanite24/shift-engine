# Shift Engine — Repository Agent & Contributor Rules

All contributors and AI agents working in `shift-engine` MUST follow these rules.

## Zero Guessing — 100% RE Source-of-Truth Only (MANDATORY)

Across **every title** (FH1, FH2, FM3, FM4) and **every subsystem** (shaders, lighting, sky/ToD, bloom/post-FX, materials, world streaming, HUD/minimap, physics, audio): **guessing is strictly prohibited**.

- **NEVER eyeball screenshots to invent or tune magic shader multipliers**, fake sky rolloffs, synthetic ambient lifts, heuristic substring material classifiers, guessed headlight frustums, guessed minimap projections, or unverified struct/vtable offsets.
- **Every formula, constant, material flag, and layout MUST trace to verified retail ground truth:**
  - **FH1 (TU4):** disassembled Xenos `.fxobj` microcode (`horizon1-recomp/tools/re/fxobj-inspect.py` + `XenosRecomp.exe`), live `FH1FRM01` frame dumps (`inspect-fh1-pixel.py`), TU4 Ghidra (`ghidra-mcp.py --game fh1`), and retail `media/` assets (`.rmb.bin`, `.pgeo`, `.carbin`, `.xml`, `.xds`, `.bix`, `947_HUD`, `gamedb.slt`).
  - **FH2 (TU2):** mounted disc + TU2 via `shift-re-tool explain`, TU2 Ghidra (`ghidra-mcp.py --game fh2`), and Lavender oracle observations.
- If a formula cannot be proved from retail code/shaders/assets, **stop and trace it first** — never ship a heuristic approximation.

## Promoted Primary Product — Full Modification Freedom in `shift-engine`

- **Live `horizon1-recomp` (Pinyon Shift TU4) is the promoted primary product.** The standalone `carview` native port was an earlier experiment; do **not** treat standalone `carview` preservation, legacy `carview` world simulation, or past native-port assumptions as a barrier.
- **You are explicitly authorized to modify, refactor, simplify, or replace anything in `shift-engine`** (`apps/carview/`, `libs/world/`, `libs/forzatech_render/`, `libs/forzatech_audio/`, `libs/fh1data/`, shaders, pipelines, streaming, etc.) directly to make the promoted `horizon1-recomp` backend 100% guest-authoritative, faithful, and root-cause-clean.

## FH1 Guest-Authoritative Single-Subsystem Contract (MANDATORY)

When working on `libs/forzatech_render/`, `libs/world/`, `libs/fh1data/`, or `apps/carview/` for live `horizon1-recomp` (TU4):

- **Single Authority Rule:** Under `horizon1-recomp`, the running TU4 PowerPC engine owns **what exists, where it is, how it animates, which LOD/pass/material it uses, and when it is visible**; `shift-engine` owns spec-exact retail decoding, `.fxobj`-family shading, and fast Vulkan execution. Never keep two competing owners active for the same object class (no category-wide `live_cat_mask` wiping, no spatial hide-spheres fighting static batches, no standalone `OpenWorldBackend` simulation fighting the guest). Feel free to reshape or delete standalone `carview` simulation code whenever it conflicts with guest authority.
- **Zero Silent Fallbacks:** Never silently substitute wrong textures (`material_index % n_mt`), drop `.bundle` (`type 1/3`) slots on non-terrain materials, omit cubemap/material constants from deduplication keys, or fall back to guessed UV offsets / fabricated actors. Unresolved bindings/layouts must surface explicitly as diagnostic counters and fail structural verification.
- **One Vertical Slice + 4-Level Structural Oracle + Negative Controls:** Do NOT batch 10–15 unrelated visual fixes. Fix **one subsystem at a time** (Scene → Submission → GPU Bindings → Object-Masked Visual/Temporal), verified by a failing-before-fix structural test + negative control + lifecycle checks before retiring the duplicated heuristic code. Never treat full-frame `global_parity_loss` or asset-inventory scripts as proof of object correctness.

## FH2 start here

Read [FH2 milestones and current handoff](docs/FH2.md) before choosing work. It is the only FH2 plan. Keep one active player journey and one earliest unresolved transition. Reproduce it on the integrated build, trace TU2 and mounted data, fix it, then replay through the next transition. Update the handoff in place. Historical findings, tool examples, test scores and issue lists cannot assign parallel priorities or establish playability.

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
- **Never add +1 line** to any baselined monolith (`sfx_engine.cpp`, `launcher_core.cpp`, `drive_*.cpp`, `world_anim.cpp`, `showroom_*.cpp`, `vfx.cpp`, etc.). Extract new features into a focused `<750 LOC` translation unit under `apps/carview/{render,audio,fmv,ui,screens,runtime}/` or `libs/*/` and register it in `CMakeLists.txt` (`Q015` enforces title-agnostic shared engine subdirs; `Q017` blocks new flat files in `apps/carview/`).
- **Never edit `config/code-quality-baseline.json` or `config/parity-guardrails.json` upward**, add files to them, or lower strict parity floors — `--verify-baseline` rejects any weakening. When a refactor shrinks a baselined file or deletes FH2 glue, run `python tools/check-code-quality.py --tighten` and commit the tightened baseline/guardrails.
- **`Q018` — Strict 1:1 Parity Gate Floors & Slice Freeze:** Never lower any threshold in `config/parity/*.xpad.json`, and NEVER add new FH2 slices (`slice7+`) while `parity/fh2/scorecard.json` is not `overall_gates_passed: true` (`TIER2_ELIGIBLE`).
- **`Q019` — FH2 Title-Glue Freeze & Shrink-Only Ratchet:** `apps/carview/titles/fh2/` is hard-frozen (`forbid_new_files: true`, shrink-only total LOC cap in `config/parity-guardrails.json`); `games/fh2/` is LOC-capped shrink-only. **Retire-Before-Build:** build real features in the shared ForzaTech core (`libs/*/` and `apps/carview/{render,audio,fmv,ui,screens,runtime}/`) and delete the duplicated FH2 glue as each shared subsystem comes online.
- **`Q020` — Zero Slice-Overfitting, Fake Sleep Timers, or Sine-Wave Audio:** Never reference `.xpad.json` or `slice[0-9]_`/`fh2:slice[0-9]` inside non-test engine C++ (code or comments), never add fake `k*LoadSec`/`k*SaveSec` sleep timers synced to test scripts, and never synthesize SFX/stingers with `std::sin`/`sinf` oscillators instead of playing real retail FMOD `.fev`/`.fsb` cues.

## 3. Shared Tier-0 Utilities (`libs/core`)

- Do not write file-local clones of ASCII string or file-reading helpers (`Q013` blocks new duplicates).
- Reuse `shift/core/string_utils.h` and `shift/core/io_utils.h`.

## 4. Build, Formatting, Hooks & Static Analysis

- **Fast incremental Windows builds**: Use `.\tools\fast-build.ps1` (skips CMake reconfigure, auto-loads MSVC x64 `VsDevCmd.bat`, defaults to `-Jobs 10`). Reserve `.\tools\build-windows.ps1` for initial configure or `-Clean` / `-NoLtcg` reconfigures:
  ```powershell
  .\tools\fast-build.ps1 -Target shift_forzatech_render -Jobs 10
  .\tools\fast-build.ps1 -Target shift_forzatech_audio -Jobs 10
  .\tools\fast-build.ps1 -Target carview -Jobs 10
  .\tools\fast-build.ps1 -Test -Jobs 10
  ```
- Activate local hooks once per clone: `python tools/install-hooks.py`.
- Match `.clang-format` (Google C++20, 120 columns, 2-space indent, left-aligned pointers) on all new files and modified lines:
  ```sh
  python tools/check-code-quality.py --self-test --ci --verify-baseline origin/main
  python tools/check-clang-format.py --staged
  python tools/run-clang-tidy-diff.py --build-dir build --base HEAD~1
  ```

## 5. Architecture Convergence, Live FH1 Backend Contract & Per-Title Boundaries

- `shift-engine` is a single converged multi-game racing engine shared across **FH1, FH2, FM3, FM4, and Demo Arcade**.
- **Live `horizon1-recomp` (Pinyon Shift TU4) Native Backend:** `libs/forzatech_render/` (`shift_forzatech_render.dll`, C ABI `include/shift/forzatech_render_api.h`) and `libs/forzatech_audio/` (`shift_forzatech_audio.dll`, C ABI `include/shift/forzatech_audio_api.h`) serve as the live default native Vulkan 1.3 renderer and FMOD audio backend for `horizon1-recomp` (TU4). Any ABI change must bump the corresponding ABI version and sync with `horizon1-recomp/src/native_{renderer,audio}/`, and every visual/HUD change must be verified against live lockstep Xenos (`compare=3`/`4`/`5`) and `FH1FRM01` captures.
- **FH1 Reference-First & Shared Core Extraction (Mandatory):** FH2 (Xbox 360) shares the same ForzaTech 360 architecture as FH1. Always inspect FH1's proven working shared implementation before writing or fixing any subsystem, unify shared subsystems in `libs/*/` and `apps/carview/{render,audio,fmv,ui,screens,runtime}/` (`Q015`/`Q017`), and delete per-title duplicates.
- Game-specific content, flows, UI bindings, and career rules live strictly under `games/<title>/` and `apps/carview/titles/<title>/`, dispatched through `ITitleSessionDirector`.
- SIMD assembly kernels (`libs/*/src/*_neon.S`, `*_x64.S`, `*_avx2.asm`) must keep scalar C++ reference fallbacks bit-compatible and covered by `asm_kernels_tests`.

## 6. Sub-Agents & Parallel CLI Delegation

- For FH2, one lead owns the integrated build, profile and live controller; parallelize independent TU2 tracing, implementation, and verification with separate file ownership. Outside FH2, parallelize independent workstreams with separate ownership.
- For Antigravity sub-agents (`invoke_subagent`), always use `Model: "Gemini Neon (High)"` (or `Model: "inherit"` when the parent is already on Gemini Neon High) — do not default to `pro`, `flash`, or `flash_lite` unless explicitly requested by the user.
- Leverage the local **Codex CLI** (`codex exec ...` via `codex.ps1`) in parallel for independent implementation, refactoring, and test-authoring tasks on non-overlapping files, then review, build, and verify all changes through local quality gates before committing.

## 7. Clean-Room Provenance, White-Box Oracle Parity & Anti-Hallucination Contract

- **Clean-room boundary:** Engine code under `libs/`, `apps/`, `games/`, and `tests/` must be independently written — never paste decompiler output, guest symbols (`sub_82...`), or retail assets (`python tools/check-provenance.py`). Any white-box runtime instrumentation lives strictly on the oracle/tooling side, never inside `shift-engine` C++.
- **Evidence and regression:** Follow [source rules](docs/FH2.md#source-rules-for-gameplay-changes) for FH2 and the Zero-Guessing RE law above for all titles. Verify changes with focused C++/Python tests, mounted corpus checks, real decomp/shader contracts, and targeted live/visual checks. Do not run the full 7-slice FH2 side-by-side live video parity suite unless explicitly requested.
- **Zero self-referential test theater (`Q016` / `Q018`):** Never use `jump_stage`, `trigger_event`, headless-only parity forks, fake sleep timers, or synthetic FMV/audio fallbacks.
- **Anti-Hallucination Reporting Law (MANDATORY):**
  - **NEVER** claim `"PASS"`, `"100%"`, `"complete"`, or `"1:1 parity"` on any slice unless `strict_parity_passed == true` under the non-negotiable floors in `config/parity-guardrails.json` (`MS-SSIM >= 0.75`, `ΔE00 <= 10.0`, `LUFS <= 3.0 dB`, `env_corr >= 0.70`, `oct <= 6.0 dB`). Anything below those floors MUST be reported honestly as **`SMOKE_ONLY (PARITY FAIL — GAPS OPEN)`**.
  - **Mandatory 5-Axis Defect Audit:** Whenever inspecting captured screenshots or video via `read_file`, explicitly report visible mismatches honestly before claiming any improvement across: **(1) World/Festival Props & Layers, (2) Car Spawn & Road Trajectory, (3) Lighting/Materials/Car Paint/Flicker, (4) Anark UI4 Layout/Icons/Loading/Transitions, (5) Live Audio Mix & Events**.
- Follow the **SPVA** loop (**S**pec -> **P**lan -> **V**erify -> **A**udit): verify `ctest --test-dir build -LE corpus -j 8 --output-on-failure`, `check-code-quality.py`, `check-provenance.py`, and targeted visual/playtest verification.

### FH2 porting tools and evidence workflow

Use the [tool reference](tools/re/FH2_WORKFLOW.md) for the current blocker only. Use FH1 for shared architecture, the mounted disc plus TU2 for data, and the matching TU2 code and Lavender observations for behavior.

1. **Identify the build.** Follow [mounted setup](tools/re/MOUNTED_EVIDENCE.md) for `SHIFT_RE_TOOL`, `SHIFT_FH2_ISO` and `SHIFT_FH2_TU`. Freeze matching binaries outside the build tree and check `python -B tools/parity/ghidra-mcp.py --game fh2 --print-target`.
2. **Resolve the source.** Use `shift-re-tool explain` with the full virtual path and explicit `--tu`, plus `tools/re/fh2_index.py` and `fh2_evidence.py` to follow readers to consumers.
3. **Choose the right observation.** Use `tools/re/fh2_inspect.py`, `fh2_activation.py`, and `fh2_progress.py`.
4. **Protect saves and live results.** Follow [ORACLE_CAREER.md](tools/parity/ORACLE_CAREER.md) on private copies; never overwrite tracked `parity/` results during investigations.
5. **Share verified findings.** Query/update `tools/re/fh2_claims.py`; keep private exports, traces, saves, and retail bytes under ignored paths.

For tooling changes run `python -B -m unittest discover -s tools/re`, then repeat for `tools/parity` and `tools/race`.

## 8. Commit Messages

Use Conventional Commits: `<type>(optional-scope): <imperative lowercase summary <= 72 chars>` (`feat`, `fix`, `perf`, `refactor`, `test`, `docs`, `build`, `ci`, `chore`; no trailing period). Include a `Tests: <commands/result>` line in the body when validation ran. Never include `Co-Authored-By`, "Generated with", or any AI assistant attribution in commits, PRs, or release notes.
