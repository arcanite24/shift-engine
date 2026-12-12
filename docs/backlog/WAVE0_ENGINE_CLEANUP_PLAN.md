# Wave 0 Plan — Full-Engine Convergence (FH1 + FH2 + FM3 + FM4 + Demo)

> For FH2, use the [current handoff](../FH2.md). This cross-title reference cannot set FH2 priorities or certify gameplay.

**Status:** Complete (Wave 0.1 – 0.4 converged; verified on full Release build, CTest suite, and multi-title live Vulkan smoke)  
**Mandate:** Transform `shift-engine` into **ONE general racing game engine + thin per-game specifics** — refactoring **BOTH** FH1 (`showroom_*`, `drive_*`, `audio_host`, `sfx_engine`, `map_view`, `settings_page`, `photo_mode`, `livery_editor`, `upgrade_shop`, `ui4_*`) and Multi-Game/FH2 (`multi_game_*`, `fh2_*`, `fm4_*`) onto the exact same shared core subsystems, deleting **~41,400 LOC** of duplicated engine code and removing the root `if (mod->descriptor().id != "fh1")` split in `apps/carview/showroom_main.cpp`.

---

## 1. Target Architecture (Zero Split Between FH1 & Other Titles)

```text
libs/                          Pure portable C++20 core (ZERO SDL3/Vulkan/Win32 except libs/rhi)
  core, vfs, catalog, world, drive, cars, race, traffic, freeroam, garage, profile, audio, ui, rhi
    ^
games/<title>/                 Pure domain/career/progression/manifest state ONLY (fh1, fh2, fm3, fm4, demo_arcade)
  ZERO SDL3, ZERO Vulkan, ZERO carview headers — preserves pure-domain CTests & AGENTS.md Rule 1
    ^
apps/carview/
  render/                      ONE Global Renderer (refactored Showroom + WorldGpu behind IWorldRenderSource,
                               ICarRenderSource, ISceneLightingAdapter — MultiGameGpuHost DELETED)
  audio/                       ONE Shared AudioHost + decomposed SfxEngine (VFS + AudioTitleManifest + MasterDspChain)
  fmv/                         ONE Shared VFS/Disk FFmpeg+MF FmvPlayer (.wmv + .bik + stereo audio + subs)
  ui/                          ONE Shared Anark UI4 Runtime (Ui4SceneRenderer + UiContext + UiThemeTokens)
  screens/                     ONE Shared Racing UI Suite (HUD, WorldMap, Photo, Settings, Garage, Autoshow,
                               UpgradeShop, LiveryEditor — all catalog/interface driven)
  runtime/                     ONE Shared GameRuntimeSession + Unified Live/Scripted Loop + Rewind/Replay +
                               Camera/Input (IInputSource + SharedMemOraclePadSource) + Headless Parity
  titles/
    shared/                    Shared adapters (IWorldBackend -> WorldGpu, VFS .carbin, ISkyLightingModel)
    fh1/                       FH1-only adapters & directors (DiscCarCache/Colorado env, Fh1FestivalDirector,
                               Outposts/Hub, 1000 Club, Rally DLC, Story Intro, FH1 HUD overlay)
    fh2/                       FH2-only adapters & directors (Fh2HorizonDirector, Perks/Wheelspin, Road Trip,
                               Drivatars/H2H, Skill Chains, ANNA, Showcases, FTUE)
    fm3/                       FM3-only adapters & directors (Calendar, Season Play)
    fm4/                       FM4-only adapters & directors (World Tour, Autovista)
    demo_arcade/               Minimal reference title exercising the exact same runtime
```

**Single Entry Point:** `showroom_main.cpp` removes `if (mod->descriptor().id != "fh1") return run_multi_game_drive(...)` and launches **every** title (FH1, FH2, FM3, FM4, Demo) through one `run_game_session(config, *mod)`.

---

## 2. Five-System Full Convergence Map (FH1 + Multi-Game -> ONE Engine)

| Core System | Canonical Engine Core (Refactored `<750 LOC` TUs) | Per-Title Specifics (`titles/<id>/` + `games/<id>/`) | Duplicate Code Deleted Outright |
| --- | --- | --- | --- |
| **1. Global Renderer** | Refactor `Showroom` + `WorldGpu` + `RenderModern` + `RtScene`/`RtPipeline` (`apps/carview/render/`) behind `IWorldRenderSource`, `ICarRenderSource`, `ISceneLightingAdapter`. Gives FH2/FM3/FM4 GPU Hi-Z culling, Z-prepass, ringed UBOs, CSM+PCSS, mirrors, and RT/PT for free. | `titles/fh1/fh1_render_adapters`: `cars::bake::Bake`, `DiscCarCache`, `tirea`/`tirerally`, `DriverWristBand.skinbin`, `colorado/staticcarcubemap.xpr`.<br>`titles/shared/`: `IWorldBackend -> WorldGpu`, VFS `.carbin` + Forzavista doors/hood/trunk, ocean, `DigitalGaugeRttHost`, disc 3D LUTs, `ISkyLightingModel`, GPS/checkpoint/banner/speed-trap overlays. | `multi_game_gpu.{h,cpp}` (`-11,925`), `multi_game_showroom.*` (`-517`), `multi_game_world_lights.*` (`-379`), `multi_game_render_depth.*` (`-159`) = **`-12,980 LOC`** |
| **2. Audio Engine** | Split `sfx_engine.cpp` (`5,977`), `audio_engine.cpp` (`2,415`), `world_acoustics.cpp` (`2,838`), `runtime_radio.cpp` (`1,830`), `radio.cpp` (`1,582`), `live_multi_title_mixer.cpp` (`1,498`), and `audio_host.cpp` (`2,174`) into `<750 LOC` TUs parameterized by `IAudioAssetSource`, `IEngineBankResolver` (XML/`.fev` + `Data_Engine.MediaName`), `SfxEventMap`, `RadioManifest`, `VoManifest`, `MasterDspChain` + `pcm_tap`, and `set_fmv_audio`. | `games/fh1/fh1_audio_manifest.cpp`: Colorado/Rally/1000Club/Outpost/Wristband FEVs + mod overlay source.<br>`games/fh2/`: `Fh2AudioMaster` contour DSP + Anthem quad ambience + FH2 bank scoring.<br>Zero hardcoded `kMarqueRules` anywhere. | `multi_game_audio_host.{h,cpp}` (`-1,718`), `fh2_audio_bridge.{h,cpp}` (`-287`) = **`-2,005 LOC`** |
| **3. FMV Player** | ONE `apps/carview/fmv/` static lib + `libs/audio/src/video/` supporting VFS byte streams (`AVIOContext`/`IMFByteStream`) AND disk paths for `.wmv` (WMV3/VC-1 + WMA Pro) and `.bik` (Bink video+audio) + subtitles, piped into `AudioHost::set_fmv_audio`. | Per-title `FmvManifest` (intro playlists, movie/subtitle resolvers) in `games/<title>/` (removing hardcoded FH1 Colorado strings & `default_intro_video_candidates` from `libs/audio`). | `multi_game_fmv_runner.{h,cpp}` (`-299`) + BOTH synthetic bar visualizers (`render_cinema_presentation_frame`, `open_synthetic`) |
| **4. UI4 & Shared Screens** | Merge `AnarkUiRuntime` + `SceneScreen`/`SceneDraw` + `ui4_gpu_bridge` (`3,644`) into ONE slim `Ui4SceneRenderer` (`<600 LOC`) + injected `UiContext` (zero static globals, zero `fh1::string_hash` or `Horizon_A..E` in core). Unify & split **HUD**, **WorldMapCanvas**, **PhotoMode**, **Settings**, **Garage/Autoshow**, **UpgradeShop**, and **LiveryEditor** in `apps/carview/screens/`. | `UiThemeTokens` per title.<br>`titles/fh1/`: Horizon Hub/Outposts, 1000 Club, Rally Hub, FH1 HUD overlay, SQLite catalog/upgrade adapters.<br>`titles/fh2/`: Split `fh2_retail_ui.cpp` (`4,518`) into `<750 LOC` FH2-only overlays/Perks/Wheelspin/Road Trip menus.<br>`titles/fm3/`, `titles/fm4/`: Calendar, World Tour, Autovista. | `multi_game_shell.{h,cpp}` (`-8,007`), `multi_game_photo_mode.{h,cpp}` (`-413`), `ui4_gpu_bridge.{h,cpp}` (`-3,644` -> `<600`) ≈ **`-11,400 net LOC`** |
| **5. Core Drive Loop** | Split all 34 `drive_*.{h,cpp}` (`40,984`) + `race_view` + `replay_view` + `traffic_view` + generic OBB/AI helpers into `apps/carview/runtime/` (`<750 LOC` TUs: `game_app`, `world_session_host`, `sim_loop`, `physics_stepper`, `ai_traffic_manager`, `race_director_host`, `frame_runner`, `frame_sync`, `rewind_replay_director`, `camera_rig`, `input_router` with `IInputSource` + `SharedMemOraclePadSource`, `hud_presenter`, `screen_router`, `headless_parity_runner`). | `IGameModeDirector` per title: `Fh1FestivalDirector` (`titles/fh1/`), `Fh2HorizonDirector` (`titles/fh2/`, merging dual intro machines & wiring all `Fh2FlowActions` live), `Fm3Director`, `Fm4Director`, `DemoArcadeDirector`. | `multi_game_boot.{h,cpp}` (`-10,437`), `multi_game_replay_rewind.*` (`-2,275`), `multi_game_cameras.*` (`-461`), `multi_game_controls.*` (`-794`), `multi_game_parity_headless.*` (`-740`) = **`-14,707 LOC`** |

**Total Duplicate Code Retired:** **~41,400 LOC deleted outright**, plus **every** FH1 and Multi-Game monolith graduated off `config/code-quality-baseline.json` into `<750 LOC` TUs (`<= 400 LOC` headers).

---

## 3. Phased Execution Roadmap (Waves 0.1 – 0.4)

Every commit runs: `-j 4` Release build (`carview`, `shift-launcher`, tests), `python tools/check-code-quality.py --tighten` (when shrinking baselined files) + `--ci --verify-baseline origin/main`, `check-clang-format.py --staged`, `check-provenance.py`, and `ctest --test-dir build -LE corpus --output-on-failure`.

### Wave 0.1 — Guardrails, Data/Parity Cleanup, ONE Audio Engine & ONE FMV Player
1. **CI & Lint Guardrails:**
   - Wire `python tools/check-code-quality.py --ci` into `.github/workflows/ci.yml`.
   - Expand `Q013` to catch renamed ASCII/IO helper clones (`to_lower_ascii`, `to_upper_ascii`, `lower_copy`, `upper_copy`, `lower_name`, `audio_host_lower_ascii`, `read_file_prefix`).
   - Add unbaselined path-scoped **`Q015`** (zero title `if`s and zero `fh1data/`/`cars/sources.h`/`sqlite3.h` in `apps/carview/{render,audio,fmv,ui,screens,runtime}/`) and **`Q017`** (no new flat files in `apps/carview/`).
   - Clean or wire unwired dead test files (`tests/club_rally_tests.cpp`, `tests/club_rally_corpus_tests.cpp`).
2. **Eliminate Hardcoded Brand Tables & Parity-Gaming Dumps:**
   - Register `List_CarMake` `(ManufacturerCode -> DisplayName, IconPath)` on `StringTableResolver` and pass `IconPath` + dynamic `Textures.zip` logo index to `Ui4GpuBridge::resolve_manufacturer_logo`.
   - Replace hardcoded brand tables across `ui4_chrome.cpp` (128), `ui4_gpu_bridge.cpp`, `string_table_resolver.cpp` (85), `fm4_module.cpp` (45), `fh2_catalog.cpp` (duplicate `kHeroCars`/`kBarnCars`), and `multi_game_boot.cpp` (`is_supercar_media`/`is_road_traffic_media`).
   - Move `find_transmission_upgrade` into `Fh2Catalog`; delete `fh2_parity_tables.cpp`, `fh2_ui4_registry.cpp`, `fh2_xml_gameplay_ui.cpp`, `fh2_xml_world_track.cpp`; remap `parity/fh2/*.toml`; harden `tools/parity/audit-coverage.py` (real live call-graph reachability, reject bare `constexpr` string arrays) and `scorecard.py`.
3. **ONE Shared Audio Engine (`libs/audio/` + `apps/carview/audio/`):**
   - Split `sfx_engine.cpp` (`5,977`), `audio_engine.cpp` (`2,415`), `world_acoustics.cpp` (`2,838`), `runtime_radio.cpp` (`1,830`), `radio.cpp` (`1,582`), `live_multi_title_mixer.cpp` (`1,498`), and `audio_host.cpp` (`2,174`) into `<750 LOC` TUs.
   - Parameterize `SfxEngine` & `AudioHost` via `IAudioAssetSource` (`VfsAudioAssetSource` + `Fh1ModAudioSource`), `IEngineBankResolver` (XML/`.fev` + `Data_Engine.MediaName`, deleting `kMarqueRules`), `SfxEventMap`, `RadioManifest`, `VoManifest`, `MasterDspChain` + `pcm_tap`, and `set_fmv_audio`.
   - Move FH1 Colorado/Rally/1000Club/Outpost/Wristband bank paths into `games/fh1/fh1_audio_manifest.cpp`.
   - **Delete** `multi_game_audio_host.{h,cpp}` and `fh2_audio_bridge.{h,cpp}` (`-2,005 LOC`).
4. **ONE Shared VFS/Disk FMV Player (`apps/carview/fmv/` + `libs/audio/src/video/`):**
   - Split `fmv_player.cpp` (`2,230`) into `<600 LOC` TUs in a shared static lib linked by `carview` and all 6 FMV test targets (`tests/CMakeLists.txt:400-489`).
   - Enable FFmpeg `AVIOContext` + Windows `IMFByteStream` over VFS and disk for `.wmv` (WMV3/VC-1 + WMA Pro) and `.bik` (video + audio), piping stereo PCM into `AudioHost::set_fmv_audio`.
   - Move `default_intro_video_candidates` & Colorado subtitle strings into per-title `FmvManifest`.
   - **Delete** `multi_game_fmv_runner.{h,cpp}`, `render_cinema_presentation_frame()`, and `open_synthetic()`.

### Wave 0.2 — ONE Global Renderer
5. **Decouple & Split `Showroom` + `WorldGpu` + `RenderModern` + `RtScene`/`RtPipeline` into `apps/carview/render/`:**
   - Extract `render/scene_types.h` (`WorldVertex`, `ShowroomFrame`, `CarPoseState` with Forzavista articulated doors/hood/trunk) and `render/render_sources.h` (`IWorldRenderSource`, `ICarRenderSource`, `ISceneLightingAdapter`).
   - Move FH1-specific `DiscCarCache`, `cars::bake::Bake`, `fh1::World`, `tirea`/`tirerally`, `DriverWristBand.skinbin`, and `colorado/staticcarcubemap.xpr` into `apps/carview/titles/fh1/fh1_render_adapters.{h,cpp}`.
   - Split all 14 `showroom_*.cpp` + `world_gpu.cpp` + `render_modern.cpp` + `rt_{scene,pipeline}.cpp` into `<750 LOC` TUs (`scene_renderer`, `world_gpu_{arenas,cull,stream}`, `world_mesh_uploader`, `world_overlay_pass`, `car_material_binder`, `car_mesh_cache`, `car_deform_state`, `car_actor_driver`, `shadow_cascade_pass`, `env_cubemap_pass`, `sky_ocean_pass`, `light_glow_pass`, `vfx_skid_pass`, `pipeline_bank`).
6. **Plug FH2/FM3/FM4/Demo into the ONE Global Renderer & Delete `MultiGameGpuHost`:**
   - Implement `apps/carview/titles/shared/{world_backend_render_source,vfs_carbin_render_adapter,sky_lighting_adapter}.{h,cpp}` feeding `IWorldBackend::visual_batches()`, VFS `.carbin`, ocean plane, `DigitalGaugeRttHost`, disc 3D LUTs, `ISkyLightingModel`, and GPS/checkpoint/bonus-board/banner/speed-trap overlays into `SceneRenderer` + `WorldGpu`.
   - **Delete** `multi_game_gpu.{h,cpp}`, `multi_game_showroom.{h,cpp}`, `multi_game_world_lights.{h,cpp}`, `multi_game_render_depth.{h,cpp}` (`-12,980 LOC`).

### Wave 0.3 — ONE Anark UI4 Runtime & ONE Shared Racing Screens Suite
7. **ONE UI4 Runtime (`apps/carview/ui/`):**
   - Merge `AnarkUiRuntime` + `SceneScreen`/`SceneDraw` + `ui4_gpu_bridge.cpp` (`3,444`) into ONE `<600 LOC` `Ui4SceneRenderer` + injected `UiContext` (`IVfsUiAssetSource` + `ILocalizationProvider` + font pack), deleting all global pointer setters (`set_ui_scenes`, `g_active_bridge`, etc.) and removing hardcoded `fh1::string_hash` & `Horizon_A..E` from core UI.
   - Split `ui.cpp` & `ui4_chrome.cpp` with `UiThemeTokens`, moving FH1 chrome (`"HORIZON 2012"`, `SPONSORLOGOTILE/`, `EventTickets/`) to `apps/carview/titles/fh1/fh1_ui_chrome.cpp`.
8. **ONE Shared Screens Suite (`apps/carview/screens/`) & Delete `MultiGameShell`:**
   - Unify & split into `<750 LOC` TUs: `screens/hud/` (`SharedHudController` + `ITitleHudOverlay`), `screens/map/` (`WorldMapCanvas` merging `map_view.cpp` & `fh2_retail_ui` XDS tile compositor), `screens/photo_mode/` (absorbing `multi_game_photo_mode`), `screens/settings/` (decoupled from `race/rewards.h`), `screens/garage/` (`AutoshowScreen` + `GarageCatalogView` over `IRacingCatalog`), `screens/upgrade_shop/` (`IUpgradeCatalogProvider`), `screens/livery_editor/`.
   - Move FH1 `<sqlite3.h>` adapters, Horizon Hub/Outposts, 1000 Club, Rally Hub to `apps/carview/titles/fh1/`; split `fh2_retail_ui.cpp` (`4,518`) into `<750 LOC` FH2-only screens in `apps/carview/titles/fh2/` (`fh2_hud_overlay`, `fh2_perks_wheelspin_ui`, `fh2_career_menus`).
   - **Delete** `multi_game_shell.{h,cpp}`, `multi_game_photo_mode.{h,cpp}`, and legacy `ui4_gpu_bridge.{h,cpp}` (`~-11,400 net LOC`).

### Wave 0.4 — ONE Unified Core Drive Loop & Per-Title Mode Directors
9. **Refactor FH1 `drive_*.cpp` (`40,984 LOC`) into ONE Shared `apps/carview/runtime/`:**
   - Decouple `drive_session.h` (`68` `#include`s) into lean `GameRuntimeSession` + `IGameModeDirector` + `IInputSource` (`PhysicalSdlInputSource`, `ScriptedPadInputSource`, `SharedMemOraclePadSource` for `Local\FH2OraclePad`).
   - Split `drive_*.cpp`, `race_view`, `replay_view`, `traffic_view`, and generic OBB/AI helpers from `fh2_road_gameplay` into `<750 LOC` TUs in `apps/carview/runtime/` (`game_app`, `world_session_host`, `sim_loop`, `physics_stepper`, `ai_traffic_manager`, `race_director_host`, `frame_runner`, `frame_sync`, `rewind_replay_director`, `camera_rig`, `input_router`, `hud_presenter`, `screen_router`, `headless_parity_runner`).
10. **Extract All Per-Title Directors & Delete `multi_game_boot.cpp`:**
    - Extract `Fh1FestivalDirector` (`titles/fh1/`), `Fh2HorizonDirector` (`titles/fh2/`, merging dual intro machines & wiring **every** `Fh2FlowActions` output live — `request_car_swap`, `request_coastal_spawn`, `is_blocking_driving()`, `request_fmv_vpath`, real `RaceDirector` finish), `Fm3Director` (`titles/fm3/`), `Fm4Director` + `fm4_autovista` (`titles/fm4/`), and `DemoArcadeDirector` (`titles/demo_arcade/`).
    - Delete `if (mod->descriptor().id != "fh1")` from `showroom_main.cpp`.
    - **Delete** `multi_game_boot.{h,cpp}`, `multi_game_replay_rewind.{h,cpp}`, `multi_game_cameras.{h,cpp}`, `multi_game_controls.{h,cpp}`, `multi_game_parity_headless.{h,cpp}` (`-14,707 LOC`).
11. **Final Guardrail Lock & Live Multi-Title Smoke:**
    - Migrate `config/ftue/fh2_first30_m*.shftue` and `tests/fh2_ftue_runner_tests.cpp` off `jump_stage`/`trigger_event` onto real XInput + real world triggers.
    - Activate **`Q014`** (no hardcoded car/brand tables in shared code) and **`Q016`** (no synthetic video fallbacks or self-faking `.shftue` verbs) in `tools/check-code-quality.py`.
    - Verify full non-corpus CTest suite + visible-window Windows live smoke across **FH1, FH2, FM3, FM4, and Demo Arcade** running on the ONE shared engine.

---

## 4. Exit Criteria for Wave 0 (Before Phase 2 `lavender_shift.exe` Side-by-Side Parity)

- **Zero `multi_game_*` parallel engine:** `multi_game_boot`, `multi_game_gpu`, `multi_game_shell`, `multi_game_audio_host`, `multi_game_fmv_runner`, `multi_game_replay_rewind`, `multi_game_cameras`, `multi_game_controls`, `multi_game_photo_mode`, `multi_game_parity_headless` ALL deleted (**~41,400 LOC** removed).
- **ONE entry point:** `showroom_main.cpp` launches FH1, FH2, FM3, FM4, and Demo through the exact same `run_game_session(config, *mod)` with zero `id != "fh1"` forks.
- **ONE Global Renderer, Audio Host, FMV Player, UI4 Runtime, Shared Screens Suite, and Drive Loop** — every file in `apps/carview/{render,audio,fmv,ui,screens,runtime}/` under `<= 750 LOC` (`.h <= 400 LOC`), zero title `if`s, zero `fh1data/`/`cars/sources.h`/`sqlite3.h` leaks.
- **Zero hardcoded brand/car tables**, **zero FH2 parity-gaming dumps**, **zero synthetic FMV visualizers**, **zero `jump_stage`/`trigger_event` FTUE shortcuts**.
- **`check-code-quality.py --ci`** running in `.github/workflows/ci.yml` with `Q013`–`Q017` active, tightened `config/code-quality-baseline.json` (all targeted FH1 & multi-game monoliths graduated), `check-provenance.py` green, and 100% of non-corpus CTests + live smoke green for both FH1 and FH2.

---

## 5. Wave 0 Completion Summary

- **Zero `multi_game_*` parallel engine:** Deleted `multi_game_boot.{h,cpp}`, `multi_game_gpu.{h,cpp}`, `multi_game_shell.{h,cpp}`, `multi_game_audio_host.{h,cpp}`, `multi_game_fmv_runner.{h,cpp}`, `multi_game_photo_mode.{h,cpp}`, `multi_game_cameras.{h,cpp}`, `multi_game_controls.{h,cpp}`, `multi_game_replay_rewind.{h,cpp}`, `multi_game_parity_headless.{h,cpp}`, `multi_game_showroom.{h,cpp}`, `multi_game_world_lights.{h,cpp}`, `multi_game_render_depth.{h,cpp}`, `multi_game_car_filter.{h,cpp}`, `multi_game_preset_config.{h,cpp}`, `multi_game_asset_audit.{h,cpp}`, `ui4_gpu_bridge.{h,cpp}`, `fh2_retail_ui.{h,cpp}`, `fh2_road_gameplay.{h,cpp}`, and `fm4_autovista.{h,cpp}`.
- **Unified Entry Point & Runtime:** `apps/carview/showroom_main.cpp` (32 LOC) dispatches every title (FH1, FH2, FM3, FM4, Demo Arcade) through `run_game_session(app, *mod)` in `apps/carview/runtime/` with zero `id != "fh1"` fork, delegating title specifics polymorphically to `ITitleSessionDirector` under `apps/carview/titles/{fh1,fh2,fm3,fm4,demo_arcade}/`.
- **Wired FH2 Flow & Clean FTUE:** Wired all `Fh2FlowActions` outputs live in `Fh2SessionDirector` (`request_car_swap`, `request_coastal_spawn`, `is_blocking_driving()`, `request_fmv_vpath`, real `RaceDirector` finish/position), removed `jump_stage`/`trigger_event` from the FTUE parser/runner and all `config/ftue/fh2_first30_m*.shftue` scripts, and removed synthetic FMV fallback from `FmvPlayer::open_or_fallback`.
- **Lint Guardrails & Baseline Reduction:** Activated `Q013`–`Q017` in `tools/check-code-quality.py` (with `--self-test` coverage and CI enforcement), tightened `config/code-quality-baseline.json` from `400` -> `373` baselined files, and removed ~9,600 net LOC across the Wave 0 convergence while keeping every new module under `<= 750 LOC` (`.h <= 400 LOC`).
