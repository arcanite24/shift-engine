# Shift Engine — Milestone M6: Shared ForzaTech Core Convergence & Hardcoding Retirement

> **Purpose:** Converge **FH1, FH2, FM3, and FM4** onto one title-agnostic `GameSession` + shared ForzaTech 360 engine core (`libs/*/` + `apps/carview/{render,runtime,ui,screens,audio,fmv,shaders}/`), extract proven FH1-only subsystems out of legacy flat monoliths, retire duplicated FH2 title glue & fallback tables, eliminate remaining `Q015`/`Q019`/`Q020` leaks, and wire FM3/FM4 onto mounted disc data.
>
> **Baseline (commit `5c83d2e3`):**
> - Flat legacy monoliths (`apps/carview/*.{h,cpp}`): `239` files / `152,622 LOC` (FH1 bypasses `GameSession` via `Fh1SessionDirector::try_run_standalone()`).
> - Shared subdirs (`apps/carview/{render,runtime,ui,screens,audio,fmv,shaders}/`): `252` files / `63,433 LOC`.
> - FH2 title glue (`apps/carview/titles/fh2/` + `games/fh2/`): `43` files / `15,376 LOC` + `28` files / `10,744 LOC` = **`26,120 LOC`** (at exact `Q019` ceilings).
> - FM3 / FM4 title code: `6,069 LOC` / `5,349 LOC` (many catalog/career/tuning APIs disconnected).

---

## 1. Non-Negotiable Engineering Rules (All M6 Phases)

1. **Retire-Before-Build (`Q019`):** Never add `+1` line to `apps/carview/titles/fh2/` (`forbid_new_files: true`) or any baselined monolith in `config/code-quality-baseline.json`. Extract shared functionality into `<750 LOC` TUs under `libs/*/` or `apps/carview/{render,runtime,ui,screens,audio,fmv}/`, delete the FH2 duplicate and tighten guardrails (`python tools/check-code-quality.py --tighten`) in the same phase.
2. **True Title-Agnostic Shared Core (`Q015`):** Zero per-title includes (`titles/fh1/*`), zero `"colorado"` / `"anthem"` / `"1600_pri_65"` / `"Local\\FH2OraclePad"` / `is_fh2()` / `is_fm4()` branches in shared subdirs or `libs/`. Parameterize titles through `ITitleSessionDirector`, `TitleProfile`, `VirtualFileSystem`, `IRacingCatalog`, and `IWorldBackend`.
3. **Mounted Data & Localization First (`Q020`):** Replace hardcoded tables, synthetic physics multipliers, synthetic sleep/save timers, sine-wave SFX fallbacks, and raw English UI strings with mounted `gamedb.slt`, XML, `stringtables/*.str`, `.fev`/`.fsb`, and `.fbf`/`.bsg`/`.bgf` data. Keep synthetic fixtures strictly inside `tests/`.
4. **Fast Structural & Targeted Visual Verification:** Verify every phase with focused C++ unit tests, full non-corpus CTest (`VK_LAYER_VALIDATE_SYNC=1`), mounted corpus tests, Python tooling suites (`tools/{re,parity,race}`), `check-clang-format`, `check-code-quality --tighten --self-test --ci --verify-baseline origin/main`, `check-provenance`, and targeted `1280x720` live checks on affected titles/subsystems. Do **not** run the 7-slice side-by-side live video parity suite unless explicitly requested.

---

## 2. Ordered M6 Phases & Retirement Targets

### M6.0 — Quick Bugfixes, 2026-12-14 Playtest Regressions & Shared Boundary Hygiene
**Goal:** Close concrete bugs from our convergence audit AND the 2026-12-14 playtest archive (`.local/tooling/m5-gfx1-controller/20261214-191430/`, `bug_001..bug_005.{png,json}`, `playtest/summary.json`, `progress.log`), plus low-risk Q013/Q015/Q020 cleanups.
- **2026-12-14 playtest regressions to fix & visually verify:**
  1. **Starter Paint Picker (`bug_001.png`, `114_C_BUY_BUYCAR_COLOR`, `fh2_ftue_screens.cpp`):** Blank yellow `TitleTape`, stray floating `"Classic White"` text, 18 purple-gradient/cyan placeholder swatches instead of the actual factory paint swatches, and stranded orange dot above `"FACTORY PAINT"`.
  2. **Post-Race Credits Breakdown (`bug_002.png`, `H_POST_RACE_CREDITS_BREAKDOWN`, `ui4_grid_layout.cpp:401-435`):** `CR` coin icons overlap the trailing digits of `BALANCE 17,38[CR]` and `TOTAL +9,48[CR]` (fix alignment-aware `CreditIcon` placement for right-aligned value text nodes).
  3. **World Map (`SELECT` Map) Car-Sprite Atlas Corruption & Bucket List `{0}`/`{1}` Token Bug (`bug_003.png`, `bug_005.png`):**
     - Fix UI4 texture-pool / atlas slot aliasing causing giant car thumbnails (`side_thumbs_v3` / `Thumbnail_*.xds`) to bleed over the World Map and behind the `A Set Route` button bar after visiting Starter Picker / Buy Car.
     - Fix `ui4hud::substitute_activity_car_token()` replacing BOTH `{0}` (numeric speed/score target) AND `{1}` (car name) with the car name (`"GET CAUGHT DOING LOTUS EXIGE S IN THE LOTUS EXIGE S"` -> substitute `{0}` with the authored target value and `{1}` with the car name).
  4. **Driving Minimap Chevron Clipping (`bug_004.png`, `driving_minimap.cpp` / `ui4_map_hud_widgets.cpp`):** Fix player directional arrow clipping/colliding with green GPS polyline / nearby POI badge directly under the chevron.
  5. **Near-Field Road Markings Disappearing (`bug_004.png` at `(9990.55, 7.11, -7919.88)`):** Investigate and fix yellow/white road lane & parking markings (`H_VBLND_DECAL` / `kFlagRoad` / `kFlagVertexFade`) vanishing when the car approaches within ~15 m (audit Reversed-Z decal depth bias, `world_cull.comp` near frustum/AABB culling, and near LOD-fade bands in `world_frag.glsl` / `world_backend_render_source.cpp`).
  6. **Festival Arrival Flow (`progress.log` `flow_stage 0 -> 9`):** Trace TU2 festival arrival trigger and fix awkward arrival transition that unexpectedly tries to open a championship screen instead of smoothly running festival arrival -> starter car -> road trip progression.
- **Concrete convergence bugs & hygiene to fix:**
  1. Fix swapped `kStarterDesc[1]` / `[2]` in `apps/carview/titles/fh2/fh2_director_shell.cpp` (`TOY_SupraRZ_98` vs `BMW_Z4_11`).
  2. Fix out-of-range showcase alias indices `4`/`5` and delete dead `build_festival_banners()` in `games/fh2/src/fh2_showcases.cpp`.
  3. Fix mojibake window title `"â€”"` in `apps/carview/titles/fh2/fh2_director_world.cpp`.
  4. Fix `store_garage_shell_upgrades()` in `apps/carview/runtime/game_session_shell.cpp` ignoring `game_id` and persisting FM3/FM4 PI using `fh2_default_pi_class_bands()`.
  5. Replace synthetic `elapsed_s >= 3.2` save-dialog timer in `apps/carview/titles/fh2/fh2_retail_race_scenes.cpp` with actual `Fh2AsyncSave` completion state.
  6. Delete dead `loc_lang_fallback()` (`fh2_retail_vfs_bridge.cpp`), duplicate 3D rival nameplate projector (`fh2_hud_overlays.cpp`, delegate to shared `render_world_labels_and_nameplates`), and duplicate string helpers in `games/fh2/src/fh2_module.cpp` (clearing its `Q013` baseline entry).
  7. Parameterize `"Local\\FH2OraclePad"` (`oracle_pad_source.cpp`), `"fh2_offroad_dust"` (`game_session_sim.cpp`, `procedural_vfx.cpp`), and FH1 subtitle hooks (`fmv_player_core.cpp`) via title-agnostic options.
- **Exit gate:** `apps/carview/titles/fh2/` & `games/fh2/` tightened; new unit tests for FM3/FM4 PI band persistence & FH2 showcase lookup; all CTest + quality + provenance gates pass.

### M6.1 — Unified VFS `AudioHost` (Full FMOD `SfxEngine` + `WorldAcoustics` + `OtherCarAudio` + `Radio`)
**Goal:** One shared ForzaTech FMOD audio host across FH1, FH2, FM3, and FM4; retire FH2's duplicated audio engine and FM3/FM4's procedural sine-wave SFX.
- **Work:**
  1. Decouple `apps/carview/audio/audio_host_{core,car,radio,world_sfx}.cpp` from `titles/fh1/fh1_audio_sources.h`, raw `game_root` paths, and hardcoded `"colorado"`/`"Don Thompson"`/`1600_pri_65` strings — accept a title-supplied `AudioTitleDescriptor` + `VirtualFileSystem`.
  2. Move `libs/audio/src/{world_acoustics,sfx_load_banks,codriver_vo,vo_player,fh1_bank_catalog}.cpp` onto VFS-resolved bank/acoustics paths instead of hardcoded Colorado/Rally paths.
  3. Fold FH2's quad-ambience + `AudioMixerSnapshots` + `.lst` radio track loader cleanly into `VfsAudioHost` / unified `AudioHost`, then **delete** `games/fh2/src/fh2_live_audio_engine.{h,cpp}` (`861 LOC`) and `apps/carview/titles/fh2/fh2_audio_adapter.{h,cpp}` (`397 LOC`).
  4. **Fix missing Radio DJ Voice & Game Voice-Over narration (2026-12-14 playtest report):** Wire FH2's real `Radio_VO_EN.fsb` / `VO_EN` banks and `Radio` DJ/ident state machine + `SatNavVo` (ANNA GPS voice) + `VoPlayer` narration inside the unified VFS `AudioHost` so Radio DJs, festival/arrival/road-trip VOs, and GPS callouts play reliably across all mounted stations and events.
  5. Wire `SfxEngine`, `OtherCarAudio`, and `WorldAcoustics` into `GameSession` so FH2, FM3, and FM4 play real retail `.fev`/`.fsb` tires, wind, surfaces, impacts, turbo/backfire, UI cues, and AI car engines — retiring procedural sine-wave synthesis in `libs/audio/src/live_multi_title_mixer.cpp`.
- **Target savings:** `-1,100` to `-1,250 LOC` from FH2 title glue (`3–4` files retired); `0` sine-wave SFX fallback in retail mounted sessions.

### M6.2 — Shared Peripherals, `CarDamageState`, `SafeReset`, `CutsceneRuntime` & Optical `PhotoMode`
**Goal:** Bring FH1's proven driving, peripheral, cinematic, and photo subsystems into `apps/carview/{runtime,screens}/` so FH2, FM3, and FM4 inherit them automatically.
- **Work:**
  1. Extract `Slice12Runtime` (`libs/drive/` `wheel_ffb`, `dualsense`, `head_tracking`, `telemetry_udp`, `trainer`) + `TouchControls` + `gamepad_db.cpp` (`gamecontrollerdb.txt` + PlayStation/Switch glyph auto-detection) into `apps/carview/runtime/peripheral_host.{h,cpp}` wired into `GameSession`.
  2. Wire `drive::CarDamageState` (`libs/drive/src/damage.cpp`) into `GameSession` (visual deformation/scratches, cosmetic vs sim toggle, garage/race repair).
  3. Extract `SafeReset` (`safe_reset.cpp`) onto `IWorldBackend::collision()` + road centerline query for all titles (replacing ad-hoc recovery fallbacks).
  4. Parameterize `CutsceneRuntime` (`cutscene_runtime.cpp` + `libs/cutscene/`) off `"Colorado/Cutscenes/"` and wire it into `GameSession` for grid intro / finish / showcase / barn-find sequences.
  5. Unify `PhotoModeController` (`photo_mode.cpp` GPU post-chain DoF/bokeh, shutter blur, autofocus raycast, panning/tracking, wall collision) into shared `apps/carview/screens/photo_mode_session.cpp`, replacing the CPU-only stub.
  6. Unify `display_hdr_win.cpp`, `frame_inspector.cpp`, and `ReplayViewer` (`.rep` disk export/playback) into `GameSession`.
- **Exit gate:** Focused CTests for `PeripheralHost`, `CarDamageState` in `GameSession`, `SafeReset`, `CutsceneRuntime`, and GPU `PhotoMode`; live verification in FH2 + FH1.

### M6.3 — Shared Workshop (`PartsDb` / `UpgradeShop`), `LiveryEditor`, `HubRoom` & Shared 360 UI4 Scenes
**Goal:** Replace `MultiGameShell`'s synthetic 4-tier upgrades and FH2's bespoke garage/UI4 glue with one real DB-driven workshop, livery editor, and shared 360 UI4 scene library.
- **Work:**
  1. Parameterize `UpgradeShop` (`libs/garage/` `PartsDb`, aftermarket rims, conversions, live PI & 5-stat previews, auto-upgrade planner) and `LiveryEditor` (per-region Body/Hood/Wing/Mirrors/Rims/Tint/Calipers, `List_SpecialColors`, `Livery.zip` vinyl stack) over `IRacingCatalog` + `VirtualFileSystem` + `Localizer`.
  2. Parameterize `HubRoom` showroom track IDs (`uiautoshow`/`uiworkshop`/`uipaintshop` vs FH2 hubs vs FM3 `UITrack` vs FM4 `Homespace`) and workshop camera XMLs.
  3. Promote shared Xbox 360 UI4 scene binders (`108_C_BUY_CARSELECT`, `114_C_BUY_BUYCAR_COLOR`, `120_P_PRE_SPLASH`, `300_I_OPT_ASSISTS_DIFFICULTY`, `527_C_UPG_UPGRADES`, `568_C_UPG_WIZ_SEARCH`, `830_GAMMA_ADJUST`, `H_CONTROLLER_LOADING_SCREEN`, `H_POST_RACE_RESULTS`, `947_HUD`, `PlayerBar`, `ButtonBar`) and world-map/minimap hosts into `apps/carview/ui/` and `apps/carview/screens/map/` — eliminating hardcoded pixel overrides and `is_fh2()`/`is_fm4()` branches in `MultiGameShell`.
  4. **Retire** duplicated FH2 garage/shop/overlay/HUD/map glue (`fh2_garage_flow.*`, `fh2_retail_shop_scenes.*`, `fh2_parity_hooks.*`, `fh2_retail_vfs_bridge.*`, `fh2_retail_hud_*`, `fh2_retail_map_*`, `fh2_head_to_head.*`, `fh2_gps_checkpoints.*`, `fh2_world_fx.*`), route all FH2 UI strings through `stringtables/*.str`, and eliminate the remaining `728–1,015 ms` main-thread `hud_ms`/`input_ms` screen-transition hitches logged in `.local/tooling/m5-gfx1-controller/20261214-191430/playtest/summary.json`.
- **Target savings:** `-4,500` to `-5,800 LOC` from `apps/carview/titles/fh2/` (`14–18` files retired).

### M6.4 — Data-Driven Catalogs, Shaders (`MaterialProfile` / `CircuitTrackLighting`) & FM3/FM4 Full Wiring
**Goal:** Eliminate hardcoded career/catalog/lighting/shader tables across FH2, FM3, FM4, and shared shaders.
- **Work:**
  1. **`games/fh2/` cleanup:** Move `populate_canonical_fallbacks()` & flat test XML parsers out of `fh2_catalog.cpp` into `tests/`, replace `scan_xml_tags()` with `audio/xml.h`, deduplicate `fh2_showcases.cpp` vs `fh2_catalog.cpp`, move STFS/TU mounting to `libs/vfs/` and `ForzaProfile` helpers to `libs/profile/`, shrinking `fh2_catalog.cpp` below `750 LOC` (clearing all remaining FH2 entries in `config/code-quality-baseline.json`).
  2. **FM3 wiring (`games/fm3/` + `fm3_director.cpp`):** Connect `Fm3MotorsportSession` events/calendar/`complete_current_race()`, `fm3_tuning_pi.cpp` + `carperfpred.bin` MLP, VFS track + alternate ribbon discovery (retiring hardcoded 5 tracks & `"ribbon_00"`), real garage ownership (`is_car_owned_in_garage()`), and Drag/Drift/Multiclass HUD overlays.
  3. **FM4 wiring (`games/fm4/` + `fm4_director.cpp`):** Load tracks, cars, prize pools, and events from mounted `gamedb.slt` + VFS (retiring hardcoded 12-track/24-car/5-rival arrays in `fm4_career.cpp`), wire `Fm4CareerSession` garage/rivals/ghosts/discounts/level rewards, support alternate ribbons, and drive `MultiTodIblLightingModel` from `TrackSettings.xml`.
  4. **Shader & lighting data wiring:** Upload the active `world::MaterialProfile` parameters (foliage SSS tint, water RGB/foam, car clearcoat/flake/glass/rotor scales) and remaining `CircuitTrackLighting` fields (`shadow/light/dark_color_rgb`, `road_specular`, `crowd_*`) to shared UBOs (regenerating all 59 `.spv` + 45 `.wgsl` + `shader_manifest.json`).
  5. **Decide & clean up dead `libs/rhi` (`ModernRhiRuntime`) / `CellStreamer`:** Either integrate real `RenderGraph` / `ClusteredLight` (removing the 6-point-light forward cap and unshadowed headlight bleed) into `Renderer`, or archive unused probe-only scaffolding so there is zero dead architecture.
- **Target savings:** `-1,800` to `-2,500 LOC` from `games/fh2/`, plus complete data-driven FM3/FM4 career & physics parity.

### M6.5 — Converge FH1 Onto Unified `GameSession` & Retire Legacy `drive_*.cpp` Monoliths
**Goal:** Delete the dual-engine split permanently so **FH1, FH2, FM3, FM4, and Demo Arcade** all run on one shared `GameSession`.
- **Work:**
  1. Implement `Fh1SessionDirector::mount_and_open_catalog()` and `open_world_backend()` over `VirtualFileSystem` + `IWorldBackend` (supporting Colorado, TU4 overlay, Rally DLC `1600_pri_65`, and shared `NativeCache` acceleration for all titles).
  2. Move FH1-specific campaign/club/achievement/outpost/station/region definitions cleanly into `games/fh1/` and `apps/carview/titles/fh1/`, removing Colorado/Title-ID (`4D5309C9`) hardcoding from `libs/` and `apps/carview/`.
  3. Flip `Fh1SessionDirector::try_run_standalone()` off, verify FH1 end-to-end (boot, freeroam, hubs, upgrades, livery, races, Rally DLC, saves, audio, UI4, corpus tests), and retire obsolete legacy `drive_*.cpp` host loops (~35K–60K LOC removable across flat `apps/carview/`).
  4. Tighten `config/code-quality-baseline.json` and `config/parity-guardrails.json`, and expand `Q015` in `tools/check-code-quality.py` to block `titles/*` includes and `is_fh2()`/`is_fm4()` branches from ever returning to shared subdirs.

---

## 3. Target & Verified End-State Metrics

| Metric | Baseline (`5c83d2e3`) | M6 Target | M6 Verified End-State |
|---|---:|---:|---:|
| Active engine runtime loops | **2** (`DriveWorldHost` + `GameSession`) | **1** (`GameSession` for all titles) | **1** (`GameSession` for FH1, FH2, FM3, FM4, Demo Arcade; `DriveWorldHost` deleted) |
| `apps/carview/titles/fh2/` | `43` files / `15,376 LOC` | `<= 24` files / `<= 8,500 LOC` | `21` files / `9,103 LOC` (`-40.8%`, `22` files retired) |
| `games/fh2/` | `28` files / `10,744 LOC` | `<= 22` files / `<= 8,500 LOC` | `26` files / `8,497 LOC` (`-2,247 LOC`) |
| FH2 entries in `code-quality-baseline.json` | `4` | `0` | **`0`** (`324` total baseline entries remaining, `-33` in M6.5) |
| Flat `apps/carview/*.cpp` legacy monoliths | `152,622 LOC` (`.h+.cpp`) | `<= 95,000 LOC` (`.cpp`) | **`87,823 LOC`** (`.cpp`, `95` files; `51` legacy `drive_*`/`fh1test_*` files retired) |
| Shared FMOD audio / peripherals / damage / photo / workshop | FH1-only | **All 4 titles (FH1, FH2, FM3, FM4)** | **All 4 titles** on shared `FmodSessionAdapter`, `PeripheralHost`, `SessionDamageHost`, `PhotoModeSession`, `SharedWorkshopHost`, `SharedPaintLiveryHost` |
| Procedural sine-wave SFX on retail discs | Active in FM3/FM4 | **0** | **`0`** (real XMA2/FSB banks verified live on FH1, FH2, FM3) |
| Hardcoded Title ID / `1600_pri_65` / `Tracks/{Colorado,Anthem}` in `libs/` audio/cars/world/freeroam | ~25+ sites | Parameterized via `xbox_content_paths.h` & VFS | **Parameterized** (`shift/core/xbox_content_paths.h`; `Q015` expanded to block `titles/*` includes and `is_<title>()` helpers) |
