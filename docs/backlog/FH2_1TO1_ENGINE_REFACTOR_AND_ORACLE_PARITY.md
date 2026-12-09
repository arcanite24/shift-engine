# Main Project Goal: Subsystem-First, White-Box Oracle 1:1 FH2 Port on Shared ForzaTech Core

**Status:** Active Master Plan — **Hard Reset after `d80226e2` Post-Mortem** (replaces the old Slice-0..6 vertical-slice roadmap, `PORT_FH2_360.md`, `FH2_P4_P5_P6_ARCH_PLAN.md`, `PARITY_V2_AND_FTUE_30MIN_PLAN.md`, and `MULTI_GAME_BACKLOG.md`)
**Primary Target:** True 1:1 playable Forza Horizon 2 (Xbox 360, `4D530AA4` + TU2) against the live recomp oracle (`lavender_shift.exe`), built on **one shared ForzaTech core** with FH1 (`4D5309C9`).
**Current Honest Baseline (`parity/fh2/scorecard.json`):** **`BROKEN_STABILITY` (`40.0%` headline cap)** — `P4 Visual MS-SSIM = 0.57` (gate `>= 0.88`), `P5 UI SSIM = 0.58` (gate `>= 0.98`), `P6 Audio env_corr = 0.124` (gate `>= 0.85`), Tier 1 `flicker_failed` (`car_flip = 0.3695% > 0.15%`, `spikes = 1`) and `audio_not_live_sdl_tap`. **Slices 7+ are FROZEN until Phases 0–5 pass strict 1:1 gates.**

---

## 1. Post-Mortem: Why the Previous Approach (`d80226e2`) Failed

Audit of the codebase, `parity/fh2/scorecard.json`, and all 6 live Oracle-vs-Shift recordings (`side_by_side.mp4`) exposed four structural failures that made FH2 feel like random pieces glued together despite sharing ~80% of ForzaTech with FH1:

1. **FH1 and FH2 still ran on two different engines.**
   - `Fh1SessionDirector::try_run_standalone()` (`apps/carview/titles/fh1/fh1_director.cpp`) unconditionally bypassed `GameSession` and ran FH1's proven 145k-LOC data-driven engine (`DriveApp` + `DriveWorldHost`, `map_view.cpp`, `upgrade_shop.cpp`, `hub_scene.cpp`, `race_view.cpp`, `game_hud_*.cpp`, `sfx_engine.cpp`).
   - FH2 ran on `GameSession` (the dismantled carcass of `multi_game_boot.cpp`) plus **32,192 LOC of FH2-only glue** (`apps/carview/titles/fh2/`: 49 files / 19,757 LOC; `games/fh2/`: 34 files / 12,435 LOC).
   - Proven shared libraries sat completely unused (`libs/garage/` for all 44 `gamedb.slt` upgrade tables, `libs/freeroam/src/skills.cpp`, plus **11 `staged_unwired_files`** flagged in `scorecard.json`).

2. **Relaxed per-slice `.xpad.json` gates manufactured duct tape and false "PASS" claims.**
   - Lowering per-slice gates to `MS-SSIM >= 0.32–0.46` and `ΔE00 <= 22.0` produced `7/7 PASS (100%)` while live videos showed broken gameplay:
     - **Missing festival world layers:** Castelletto (`slice1`) and Sisteron Hub (`slice2/3/5`) lacked festival stages, tents, sweeping spotlights, crowds, barriers, and balloons present in `lavender_shift.exe`.
     - **Broken trajectory masked by fake triggers:** In `slice2` and `slice5`, Shift's R8 slammed into a parking-lot curb at 2 km/h while Oracle drove smoothly into Sisteron Hub — yet a fake proximity prompt still teleported Shift into the Hub menu.
     - **Broken Anark UI4 & wrong assets:** Exploded `830_GAMMA_ADJUST` Video Calibration (`slice1`), blank white Garage tiles and hand-drawn orange `BUY AND INSTALL` modal (`slice5`), and **FH1 Colorado dam artwork** on FH2 loading screens (`slice3–6`).
     - **Slice-overfitted hacks:** 5 stacked competing UI state machines in `fh2_director_input.cpp`, hardcoded Sisteron-only event trigger (`is_near_citadel_circuit_trigger`), fake sleep timers literally synced to `.xpad.json` timestamps (`kSwapLoadSec = 6.2`, `kAutoUpgradeSaveSec = 5.8`, `10.0 s` Grid Intro), `std::sin()` sine-wave stingers in `fh2_audio_stingers.cpp`, offline WAV post-processing (`fh2_audio_master.cpp`), hardcoded RGB floors overriding `TimeOfDayA.xml` (`fh2_parity_hooks.cpp`), and 3 conflicting hardcoded Southern Europe hub/map arrays.

3. **Black-box video guessing replaced white-box ground truth.**
   - FH1 achieved near 1:1 parity by establishing exact engine behavior (`1,607` findings, `2,301` named functions, real data-driven parsers). For FH2 (`0` recorded findings), agents eyeballed 15 fps clips and layered heuristics instead of instrumenting `lavender_shift.exe` to log exact ground-truth state.

---

## 2. Non-Negotiable Anti-Hallucination Laws (Mechanically Enforced)

Every rule below is enforced mechanically by `tools/check-code-quality.py` (PostToolUse hook, pre-commit, pre-push, CI), `config/parity-guardrails.json`, `tools/parity/compare-live-session.py`, and `tools/parity/scorecard.py`:

1. **`Q018` — Strict 1:1 Parity Floors & Slice 7+ Freeze:**
   - `compare-live-session.py` enforces non-negotiable 1:1 parity floors from `config/parity-guardrails.json` (`MS-SSIM >= 0.75`, `ΔE00 <= 10.0`, `LUFS <= 3.0 dB`, `env_corr >= 0.70`, `oct <= 6.0 dB`) **regardless** of relaxed numbers in any `.xpad.json`. Runs that survive without crashing/black/silent frames below those floors are reported as **`SMOKE ONLY (PARITY FAIL — GAPS OPEN)`**, NEVER `PASS`.
   - `scorecard.py` counts only `strict_parity_passed` slices toward `live_slices` pass rate — relaxed smoke runs grant **0% parity credit**.
   - Lowering any `.xpad.json` gate or adding `slice7+` timelines while `parity/fh2/scorecard.json` fails strict gates is **blocked by `Q018`**.

2. **`Q019` — FH2 Title-Glue Freeze & Shrink-Only Ratchet:**
   - `apps/carview/titles/fh2/` is **hard-frozen** (`forbid_new_files: true`, `max_files <= 49`, `max_loc <= 19,757`, shrink-only via `--tighten`).
   - `games/fh2/` is **budget-frozen** (`max_files <= 34`, `max_loc <= 12,435`, shrink-only via `--tighten`).
   - **Retire-Before-Build Rule:** New capabilities MUST live in the shared ForzaTech core (`libs/*/` or `apps/carview/{render,audio,fmv,ui,screens,runtime}/`) and be verified on FH1 + FH2 — or directly replace and delete legacy FH2 glue files. Never add a new `fh2_*` slice file.

3. **`Q020` — Zero Slice-Overfitting, Fake Sleep Timers, or Sine-Wave Audio:**
   - Non-test C++ (`apps/`, `games/`, `libs/`) may NEVER reference `.xpad.json`, `slice[0-9]_`, or `fh2:slice[0-9]`, define fake `k*LoadSec`/`k*SaveSec` sleep timers, or synthesize audio stingers with `std::sin`/`sinf` oscillators. Legacy offenders are frozen at `+0` tolerance in `config/parity-guardrails.json` (`q020_legacy_caps`) and must shrink to `0`.

4. **White-Box First & Mandatory 5-Axis Video Defect Audit:**
   - Never tune physics, lighting, world props, UI layouts, or audio by guessing from screenshots when `lavender_shift.exe` can dump the exact runtime ground truth (pose/physics, mounted PVS/prop sets, active UI4 scenes/textures, active FMOD event names, active ToD/LUT).
   - Every time `side_by_side.mp4` is inspected, the report MUST audit all 5 axes honestly before claiming progress: **(1) World/Festival Props & Layers, (2) Car Spawn & Road Trajectory, (3) Lighting/Materials/Car Paint/Flicker, (4) Anark UI4 Layout/Icons/Loading Screens, (5) Live Audio Mix & Events**.

---

## 3. Subsystem-First Execution Roadmap (Phases 0–6)

**Rule of progression:** Fix **one foundational subsystem at a time**, delete its FH2 duplicate glue, and re-run **all 7 existing `.xpad.json` timelines as a regression suite** so every subsystem fix lifts the entire game at once.

### Phase 0 — White-Box `lavender-shift` Oracle Tracer & Honest Telemetry Diffing
- **Goal:** Turn `lavender_shift.exe` from a black-box video recorder into a white-box behavioral oracle (strictly on the oracle/tooling side; `shift-engine` stays 100% clean-room per `tools/check-provenance.py`).
- **Work:**
  1. Leverage `lavender-shift`'s existing `src/diagnostics.*`, `src/simulation_hooks.*`, `src/graphics_hooks.*`, `src/audio_mix.*`, and `src/guest_native/{scene_cull,ui_update,audio_update,loading_screen}.cpp` to emit a clean per-session `oracle_trace.jsonl` during `compare-live-session.py` runs:
     - 60 Hz player vehicle telemetry (`pos`, `yaw/pitch/roll`, `speed_mps`, `gear`, `rpm`, `steer`, `throttle`, `brake`, `surface_id`, `camera_pos`, `camera_fov`).
     - Active PVS/prop/placement groups loaded around the car (explicitly revealing what loads festival stages, tents, crowds, spotlights, and barriers at Castelletto and Sisteron Hub).
     - Active Anark UI4 scene stack, active `LoadingDefs` card/texture, active `TimeOfDay` hour & `PostProcessingZone`, and active FMOD event triggers.
  2. Extend `tools/parity/compare-live-session.py` to diff `oracle_trace.jsonl` vs Shift's `--physics-jsonl` / runtime trace and report exact **trajectory divergence (`Δpos_m`, `Δyaw_deg`, `Δspeed_mps`)**, **missing prop/asset groups**, **mismatched UI4 scene names**, and **missing FMOD cues** directly in `report.html` and `session_parity.json`.
- **Exit Gate:** Running `compare-live-session.py` on `slice1`, `slice2`, `slice3`, and `slice5` outputs exact root-cause diffs (trajectory Δpos, missing festival prop groups, mismatched UI4/loading assets, FMOD events) with zero manual guessing.

### Phase 1 — World, Festival Props, PVS `0x33`, Lighting & Flicker (`P4` + Tier 1 Flicker)
- **Goal:** Make Southern Europe look and stream like retail FH2 using the real ForzaTech data pipeline shared with FH1.
- **Work:**
  1. Using Phase 0's Oracle asset trace, restore missing festival hubs, stages, tents, spotlights, crowds, colorful barriers, balloons, and event props (`FPVS 0x33` layer masks, `Anthem.owr`/`.oww` parsing, dynamic hub/event `.pvsz`/`.crowd` activation, and replacing blanket `world_backend.cpp` filtering of `sumo_marker`/`festival_beam` with proper blend/shader handling).
  2. Fix material/lighting parity in the shared renderer (`apps/carview/render/` + `libs/world/`): proper `uipaintshop` studio lighting, `Combo_Colors` car paint resolution (fixing orange vs red R8 mismatch), retail driving-line geometry/shader, and real `TimeOfDayA.xml` + `PostProcessingZones_Safe.xml` + 16³ LUT evaluation.
  3. Fix Tier 1 flicker root cause (`car_roi_flip_rate_pct <= 0.15%`, `world_roi_flip_rate_pct <= 0.30%`, `lod_pop_spikes == 0` in `detect-flicker.py`).
- **Retire / Delete:** Remove hardcoded RGB/luma override hacks (`apply_fh2_retail_tod_lighting`, `apply_fh2_retail_render_calibration`) from `apps/carview/titles/fh2/fh2_parity_hooks.cpp`.
- **Exit Gate:** `detect-flicker.py` PASS (`car_flip <= 0.15%`, `spikes == 0`); festival stages/lights/crowds visible in `slice1/2/3/5` `side_by_side.mp4`; `P4` `MS-SSIM >= 0.80` (`>= 0.88` release target) and `ΔE00 <= 6.0` (`<= 4.0` target).

### Phase 2 — Physics, Spawn Poses, Steering & Trajectory Parity (`P3` Live Trajectory)
- **Goal:** Under identical `.xpad.json` inputs, Shift's car starts at the exact Oracle spawn and follows the exact Oracle road trajectory without hitting curbs or needing fake triggers.
- **Work:**
  1. Diff 60 Hz Oracle physics traces against Shift's `--physics-jsonl` on `slice1` (Castelletto arrival), `slice2`/`slice5` (Sisteron Hub drive), `slice3` (Citadel Circuit race), and `slice6` (Nice speed trap + rewind).
  2. Fix spawn coordinate/heading hydration, steering curve/rate, tire/surface grip (`surfacetypes.xml`), drivetrain/gearbox, and chase camera rig inside shared `libs/drive/` and `apps/carview/runtime/`.
  3. Verify `slice2`/`slice5` drives cleanly out of Sisteron parking onto the road and physically enters Sisteron Hub's real trigger volume.
- **Retire / Delete:** Delete oversized fake proximity banners and hardcoded fast-travel/arrival coordinate hacks in `fh2_freeroam_activities.cpp` and `fh2_director_world.cpp`.
- **Exit Gate:** Open-road trajectory divergence `< 3.0 m` over 10 s driving windows across `slice1`, `slice2`, `slice3`, `slice5`, `slice6`; zero curb collisions or fake teleport triggers; `P3` physics/gameplay tests 100% green.

### Phase 3 — Real Anark UI4 Runtime & Single Screen Stack (`P5` + Kill 5 State Machines)
- **Goal:** Every menu, modal, HUD element, and loading screen renders natively from FH2's retail Anark `.bgf`/`.bsg`/`.fbf` scenes and `LoadingDefs.xml` through ONE unified screen stack.
- **Work:**
  1. Fix shared Anark UI4 runtime bugs (`libs/ui/` + `apps/carview/ui/`) exposed by the Oracle UI trace:
     - Layout/pivot/scaling bug exploding `830_GAMMA_ADJUST` (Video Calibration in `slice1`).
     - Icon/artwork texture-binding bugs causing blank white tiles on `SISTERON / GARAGE` (`UPGRADES`, `MY CARS`, `BARN FINDS` in `slice5`).
     - Real 2-column `BUY AND INSTALL` Anark table binding (replacing the hand-drawn orange box in `slice5`).
     - Real FH2 `LoadingDefs.xml` background image & typography loader (eliminating FH1 Colorado dam images in `slice3–6`).
     - Retail `947_HUD` layout (minimap, objective banner, radio ticker, lap panel, tachometer).
  2. Collapse the 5 competing FH2 input/flow interceptors (`Fh2RaceUiFlowState`, `Fh2GarageFlowState`, `Fh2FreeroamUiFlowState`, `Fh2BootFlowHost`, `MultiGameShell`) into **ONE** shared screen stack modeled on FH1's `SceneScreen` / `SceneTimeline`.
- **Retire / Delete:** Delete all `.xpad.json`-synced sleep timers (`kSwapLoadSec`, `kWorkshopLoadSec`, `kAutoUpgradeSaveSec`, `10.0 s` Grid Intro, `5.4 s` save wait), duplicate starter picker (`fh2_ftue_screens.cpp` hand-drawn copy), duplicate tachometer (`fh2_tachometer.cpp`), duplicate speed-camera overlay, and `fh2_slice6_hud_scenes.cpp` slice hacks (`Q020` `slice_ref` & `fake_timer` caps → `0`).
- **Exit Gate:** `P5` `mean_ssim >= 0.92` (`>= 0.98` release target); zero blank white tiles, zero hand-drawn modal replacements, zero FH1 loading images, zero fake sleep timers across `slice0–6`.

### Phase 4 — Wire Shared Data-Driven Libraries & Delete FH2 Duplicates
- **Goal:** Eliminate every hardcoded FH2 table and connect FH2 to the exact same data-driven `libs/` modules FH1 already runs — making ALL 6 hubs, ALL 168+ championships, ALL 44 upgrade part tables, and ALL freeroam systems work automatically.
- **Work & Mandatory Deletions:**
  1. **Garage & Upgrades:** Wire `libs/garage/` (`garage.cpp`, `auto_upgrade.cpp`, `pi_calc.cpp`, `tuning.cpp`) directly to FH2's `gamedb.slt` (all 44 part slots + real prices + real physics/PI) → **DELETE** fake 8-category upgrade shop in `fh2_retail_shop_scenes.cpp` and bespoke `fh2_garage_flow.cpp` upgrade logic.
  2. **Skills & Freeroam:** Wire `libs/freeroam/` (`skills.cpp`, `collectibles.cpp`, `fast_travel.cpp`, `outposts.cpp`, `speed_zones.cpp`, `road_discovery.cpp`, `tunables.cpp`) directly to FH2 XML/DB → **DELETE** `apps/carview/titles/fh2/fh2_skill_chain.{h,cpp}` and `populate_canonical_fallbacks()` (~500 LOC) in `games/fh2/src/fh2_catalog.cpp`.
  3. **All Hubs, Road Trips & Championships:** Load all 6 hubs, `RoadTrips`, `RoadTripLocations`, `DestinationEvents`, `Campaigns`, `MultiStageSeriesEvents`, and `CarBuckets` directly from `gamedb.slt` + `Anthem.owr`/`.oww`/`.owt` → **DELETE** Sisteron-only `is_near_citadel_circuit_trigger()`, `make_sisteron_citadel_championship_def()`, hardcoded `"Supercars" ↔ "Hypercars"` toggle, and all 3 conflicting hardcoded hub/event tables (`fh2_retail_ui_tiles.cpp`, `fh2_retail_map_scene.cpp`, `fh2_tach_and_map.cpp`).
  4. **World Map:** Extract/share FH1's `MapProfile*.xml`-driven `map_view.cpp` into `apps/carview/screens/map/` → **DELETE** `fh2_tach_and_map.cpp`.
- **Exit Gate:** `staged_unwired_count == 0` in `scorecard.json`; `apps/carview/titles/fh2/` shrunk by `>= 40%` LOC and tightened in `config/parity-guardrails.json`; any hub/championship in Southern Europe is playable from disc data.

### Phase 5 — Real FMOD Audio via Live SDL Tap (`P6` + Tier 1 Audio)
- **Goal:** 100% authentic retail FMOD `.fev`/`.fsb` soundscape captured through live SDL audio tap, matching `lavender_shift.exe`.
- **Work:**
  1. Route FH2 engine, exhaust, tires, wind, collisions, UI clicks, speed traps, skill bank, countdown, rewind scrub, festival crowd/ambience, radio, and VO through shared `VfsAudioHost` + `SfxEngine` mapped against Phase 0's Oracle FMOD event trace.
  2. Wire live SDL audio tap (`capture_source == "live_sdl_tap"`) into `audio_parity.json` and `scorecard.py`.
- **Retire / Delete:** **DELETE** `games/fh2/src/fh2_audio_stingers.{h,cpp}` (`std::sin` synthesizer; `Q020` `synth_audio` cap → `0`) and `games/fh2/src/fh2_audio_master.cpp` (offline WAV post-processor).
- **Exit Gate:** Tier 1 `audio_not_live_sdl_tap` cleared; `P6` `score >= 90%`, `env_corr >= 0.85`, `LUFS <= 1.5 dB`, `oct <= 3.0 dB`, `centroid <= 15%`.

### Phase 6 — Full Single-Engine Graduation (FH1 + FH2) & Unlock Slices 7+
- **Entry Prerequisite:** Phases 0–5 ALL pass strict 1:1 gates across `slice0–6` (`scorecard.json` `verdict == TIER2_ELIGIBLE`, `overall_gates_passed == true`, `q020_legacy_caps` empty).
- **Work:**
  1. Retire `Fh1SessionDirector::try_run_standalone()` as FH1 migrates cleanly onto the converged, battle-tested shared core with zero FH1 regression.
  2. Unfreeze `Q018` slice cap and add remaining FH2 coverage slices (Showcases, Bucket Lists, Barn Finds, Car Meets, Horizon Finale, Fast & Furious `4D530AB5`) against strict 1:1 floors from day one.
