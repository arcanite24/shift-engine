# Core Multi-Game Racing Architecture & Future-Readiness (`ARCH-*`, `FUT-*`)

> For FH2, use the [current handoff](../FH2.md). This cross-title reference cannot set FH2 priorities or certify gameplay.

> **Scope:** Refactoring Shift Engine from an FH1-coupled codebase into a clean, acyclic, **racing-games-only** C++20 multi-game engine supporting **FH1, FH2 (360), FM3 (360), and FM4 (360)**, with explicit architectural seams ready for **Xbox One ForzaTech** (`FUT-01`–`FUT-10`) and **non-Forza racing games** (`FUT-11`–`FUT-20`).

---

## 1. Current Coupling Baseline (Empirical Codebase Audit)

Before refactoring, every library and application in `shift-engine` was audited for FH1-specific coupling (`colorado`, `fh1::`/`fh1data/`, `gamedb.slt`, hardcoded UI4 scene IDs, FH1 gameplay terms such as `wristband`/`1000 club`/`horizon rally`/`outpost`, and hand-drawn `ui4::` chrome):

| Module | Size (LOC) | Current FH1 Coupling | Target Layer After Refactor |
| --- | ---: | --- | --- |
| `libs/rhi` | 21,823 | **0** (already 100% title-agnostic) | Tier 0 — `shift_rhi` |
| `libs/fh1data` | 12,104 | `fh1::` namespace, 26 Colorado refs, 360-only readers | Split → `shift_vfs` (Tier 0) + `formats/forzatech360` (Format Family) |
| `libs/data` | 314 | FH1 restriction bitmask definitions | `shift_catalog` (schema-driven rules) + per-game bitfield descriptors |
| `libs/cars` | 12,350 | 132 `fh1::` refs, hardcoded `gamedb.slt` / FH1 title ID | `shift_vehicle_assets` (core) + `forzatech360` car/DB adapters |
| `libs/drive` | 21,792 | Very clean (2 Colorado, 13 `fh1::`, 56 FH1 gameplay) | Tier 2 — `shift_drive` (core racing simulation + pluggable handling/tyre models) |
| `libs/audio` | 29,071 | 53 Colorado, 30 `fh1::`, 128 FH1 radio/VO refs | Tier 2 — `shift_audio` (RT mixer/DSP) + `audio/fmod_ex` + per-game radio/VO |
| `libs/world` | 20,023 | 102 Colorado, 270 `fh1::` (open-world PVS/HEXY/FIZ only) | Tier 3 — `shift_world` (unified `IWorldBackend`: OpenWorld + Circuit + Stage) |
| `libs/traffic` | 4,989 | Clean (1 Colorado, 4 `fh1::`) | Tier 3 — `shift_traffic` (open-world road graph & traffic plugin) |
| `libs/garage` | 3,577 | Clean (2 `fh1::`, 6 FH1 gameplay) | Tier 3 — `shift_garage` (upgrades, tuning, PI, livery core + game rules) |
| `libs/freeroam` | 9,082 | 305 FH1 gameplay refs (1000 Club, Wristbands, Outposts) | Tier 4 — `shift_activities` (open-world activity engine) + `games/fh1`, `games/fh2` |
| `libs/race` | 14,755 | 429 FH1 gameplay refs (FTC, Rally, Showcases) | Tier 4 — `shift_race` (core race director/pits/scoring) + per-game careers |
| `libs/profile` | 4,461 | 37 Colorado, 53 FH1 refs | Tier 4 — `shift_profile` (title-scoped save store + legacy importer plugins) |
| `libs/cutscene` | 1,474 | 4 Colorado, 8 FH1 gameplay | Tier 3 — `shift_cutscene` (camera spline & scripted actor runtime) |
| `libs/setup` | 3,613 | 23 Colorado, 45 `fh1::`, FH1 title ID | Tier 1 — `shift_setup` (multi-disc/ISO/STFS/XVD installer + title detector) |
| `apps/carview` | 163,186 | **308 Colorado, 534 `fh1::`, 1,739 FH1 gameplay, 3,154 `ui4::`** | Split → `shift_render` + `shift_ui` + `shift_runtime` shell + `games/<title>` |
| `apps/launcher` | 12,779 | 37 Colorado, single-game FH1 layout | Multi-game library launcher (`shift-launcher`) |

---

## 2. Target Layered Multi-Game Architecture

```text
Tier 5 — Applications & Packaging
  apps/shift-runtime (unified multi-game executable / Android libmain.so / WebGPU WASM)
  apps/launcher (multi-game library, setup, content, saves, mods, Android Wi-Fi sync)
  apps/tools (carbake, soundbake, profile-import, corpus & parity runners — title-parameterized)
        |
        v
Tier 4 — Game Modules ("Cartridges" — isolated per title, zero cross-game deps)
  games/fh1_horizon      games/fh2_360       games/fm3_360       games/fm4_360
  [Future: games/fh3_xb1, games/fm6_xb1, games/thirdparty_racer]
        |
        v
Tier 3 — Format Families & Middleware Runtimes (pluggable by Game Module)
  formats/forzatech360   (ZIP/LZX, .xds, .xpr, .carbin v0x0D..0x11, FPVS, HEXY, .col/.fiz, MLP, .str)
  [Future: formats/forzatech_xb1 (.swatchbin, .modelbin, .plib, .lightdb, XVD)]
  [Future: formats/thirdparty_*]
  ui/shift_ui_anark      (Anark UI4 .bgf/.bsg/.fbf + .dt VFonts + .abc/.sbm + DigitalGauges)
  [Future: ui/shift_ui_scaleform, ui/shift_ui_custom]
  audio/fmod_ex          (FEV1 0x3700/0x4000, FSB4, XMA2, MP3)
  [Future: audio/fmod_studio (.bank), audio/wwise]
        |
        v
Tier 2 — Racing Core Subsystems (100% title-agnostic, headless C++20, zero Vulkan/SDL deps)
  shift_drive       (vehicle physics, pluggable tyre/handling/damage/assist models, rewind, AI, FFB, UDP)
  shift_world       (IWorldBackend: OpenWorldStreamer / CircuitTrackLoader / StageLoader, BVH8 collision, sky/IBL/TOD, VFX)
  shift_race        (RaceDirector, lap/sector/split timing, pit stops, multi-class, drag/drift/rivals, replays)
  shift_garage      (garage roster, tuning, upgrade tree, PI evaluator interface, GPU vinyl/livery baker)
  shift_activities  (open-world collectibles, speed zones, stunts, challenges, road discovery, traffic)
  shift_audio       (lock-free SPSC RT mixer, engine DSP, 3D acoustics, radio/music/VO scheduler)
  shift_ui          (retained UI list, layout, hit-testing, IUiRuntime, typography/atlas, parity audit hooks)
  shift_profile     (title-scoped multi-profile saves, rolling backups, LAN sync, IProfileImporter)
        |
        v
Tier 1 — Engine Presentation, RHI & Content Foundation
  shift_render      (GPU-driven WorldGpu, car/track/cockpit/livery shaders, CSM/IBL/post/RT, Photo Mode)
  shift_rhi         (Vulkan 1.3, Metal 3/MoltenVK, DirectX 12, WebGPU)
  shift_vfs         (virtual mount stack: discs, multi-disc, title updates, DLC, mods, OPFS)
  shift_setup       (title fingerprinting, XISO/STFS/XVD/archive extraction, zero-bake indexers)
```

---

## 3. Core Architecture Refactoring Backlog (`ARCH-01`–`ARCH-44`)

### 3.1 Game Module Boundary & Title Registry (`ARCH-01`–`ARCH-04`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **ARCH-01** | **[DONE] Define `IGameModule` & `GameDescriptor` Contracts** | Created `libs/core/include/shift/game_module.h` (`shift_core`) defining the coarse-grained racing-only cartridge interface: title ID, display metadata, format-family/world-mode/lighting/UI/audio/video/physics enums, `GameCapabilities`, `GameContentPaths`, `WorldSpawn`, and `IGameModule` (RTTI-free, zero per-substep virtual calls). | — | M | **Met** (`libs/core`, `multi_game_arch_tests`). |
| **ARCH-02** | **[DONE] Title Registry & CLI/Runtime Game Selection** | Created `TitleRegistry` (`libs/core/include/shift/title_registry.h`), `resolve_game_state_paths()` (per-game `games/<id>/` with automatic legacy FH1 fallback), and `--game <id>` / `--list-games` / directory auto-detection in `apps/carview/drive_cli.*`. | `ARCH-01` | M | **Met** (`multi_game_arch_tests`, `carview --list-games`). |
| **ARCH-03** | **[DONE] Extract FH1 into `games/fh1` Module (Strangler-Fig Migration)** | Enriched headless `shift_game_fh1` (`Fh1GameModule`: Colorado/Rally/Showroom manifests, named spawns, opening car/outpost/barn metadata), created `shift_game_fh1_gameplay` (`games/fh1/gameplay/`) holding extracted FH1-only gameplay modules (`campaign_director`, `campaign_ui`, `first_time_career_ui`, `story_intro`, `club_menu`, `club_screens`, `club_view`, `career_page`, `events_page`) with forwarding headers, and scrubbed `fh1data/`/`fh1::` leaks from core multi-game headers (`racing_catalog.h`, `anark_runtime.h`, `world_backend.h`, `sky_lighting.h`) via `forzatech360/*`. | `ARCH-01`, `ARCH-02` | XL | **Met** (0 `games/*` includes in `libs/*`, 87/87 CTest green, `string_refs_tests` scans `games/fh1`). |
| **ARCH-04** | **[DONE] Decouple `apps/carview` into `shift_render` + Thin `shift_runtime` Host** | Unified `carview` host dispatch (`main.cpp`, `drive_cli.cpp`, `showroom_main.cpp`, `multi_game_boot.cpp`) polymorphically behind `TitleRegistry` & `IGameModule` across `fh1`, `fh2`, `fm3`, and third-party `demo_arcade` (`carview --game demo_arcade` boots procedural oval + GT cars on Vulkan/DX12 with zero disc files), keeping FH1 CLI/save/test parity 100% intact. | `ARCH-03` | XL | **Met** (`carview --list-games` lists all 5 modules, `demo_arcade` boots on GPU, 87/87 CTest pass). |

### 3.2 Virtual File System, Multi-Disc Mounting & Format Families (`ARCH-05`–`ARCH-08`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **ARCH-05** | **[DONE] Layered Virtual File System (`shift_vfs`)** | Built `libs/vfs` (`shift_vfs`) with thread-safe priority mount stack (`Base Disc < Disc 2 < TU < DLC < Mods`), case-insensitive path normalization, `DirectoryMount`, `ZipArchiveMount`, direct-from-ISO `XisoMount`, `MemoryMount`, and transparent `read_nested_member` (ZIP Store/Deflate/XMem LZX). | — | L | **Met** (synthetic + concurrent tests + live FH2 XGD3 ISO mount in `multi_game_arch_tests`). |
| **ARCH-06** | **[DONE] Parameterize `libs/fh1data` → `formats/forzatech360`** | Added `Forza360Layout` presets (`fh1`/`fh2`/`fm3`/`fm4`), case-insensitive `resolve_layout_path()`, `ft360`/`forzatech360` namespace aliases, `forzatech360/layout.h`, and `shift_forzatech360` / `shift::forzatech360` CMake aliases with 100% backward compatibility. | `ARCH-05` | M | **Met** (`fh1data_tests` + `multi_game_arch_tests`). |
| **ARCH-07** | **[DONE] Multi-Disc XISO & STFS Content Package Installer (`shift_setup`)** | Added `setup/title_fingerprint.h` (clean-room XEX2 Execution ID metadata reader, `fingerprint_directory`, `fingerprint_iso_path` for FH1, FH2, FM3 Disc 1+2, FM4 Disc 1+2), `install_disc2_directory()`, and title-ID-aware STFS destination routing in `libs/setup/src/stfs.cpp`. | `ARCH-05` | M | **Met** (synthetic + real FH1/FH2 ISO/FM3 disc fingerprinting verified). |
| **ARCH-08** | **[DONE] Pluggable Archive & Texture Codec Registry** | Built `ArchiveCodecRegistry` (`zip_store`, `zip_deflate`, `zip_xmem_lzx`, `xiso_gdfx`, `stfs`) and `TextureCodecRegistry` (`xds_v3`, `dds`, `tga`) in `libs/vfs/include/shift/vfs/codecs.h` ready for XB1 `.minizip`/`.swatchbin` and non-Forza codecs. | `ARCH-05`, `ARCH-06` | M | **Met** (synthetic codec round-trip tests pass in `multi_game_arch_tests`). |

### 3.3 Schema-Adaptive Database & Catalog Layer (`ARCH-09`–`ARCH-11`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **ARCH-09** | **[DONE] Title-Agnostic `IRacingCatalog` & Schema-Adaptive SQLite Adapter** | Built `libs/catalog` (`shift_catalog`) with `IRacingCatalog` and `ForzaSqliteCatalog` introspecting `PRAGMA table_info` at open time to map FH1 (221 tables), FH2 (260 tables), FM3 (177 tables), and FM4 `gamedb.slt` into canonical `CatalogMake`/`CatalogCar`/`CatalogTrack`/`CatalogEvent` structs. | `ARCH-06`, `RE-08` | L | **Met** (opens real FH1, FH2 ISO, and FM3 `gamedb.slt` cleanly with 0 errors). |
| **ARCH-10** | **[DONE] In-Memory SQLite Merge & `.sql` Patch Applicator** | Implemented `ForzaSqliteCatalog::apply_merge_sqlite()` (in-memory `ATTACH` + shared-column `INSERT OR REPLACE`) and transactional `apply_sql_patch()` with automatic rollback on SQL errors. | `ARCH-09` | M | **Met** (synthetic merge + SQL patch + rollback tests pass in `multi_game_arch_tests`). |
| **ARCH-11** | **[DONE] Parameterized Event Restriction & Eligibility Evaluator** | Extended `libs/data/event_restrictions` with `RestrictionRuleTable` presets (`fh1`, `fh2`, `fm3`, `fm4`) supporting all empirically verified FM3/FH2 bits alongside 100% backward-compatible FH1 decoding. | `ARCH-09` | S | **Met** (decodes 120/120 FH1, 716/716 FH2, and 262/262 FM3 retail rows = 1,098/1,098). |

### 3.4 Vehicle Asset & Physics Simulation Abstraction (`ARCH-12`–`ARCH-16`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **ARCH-12** | **[DONE] Multi-Version `.carbin` Loader (`0x0D`/`0x0B` through `0x11`/`0x10`+)** | Extended `libs/fh1data` (`carbin.h/.cpp`) to decode FM3 (`part_marker == 2`, `FLOAT16_4` + `FLOAT16_2` + packed normal 16B/40B vertices) alongside FH1/FH2 (`part_marker == 5`) into canonical `CarbinVertex` pools. | `ARCH-06`, `RE-09` | L | **Met** (3,421/3,421 FM3 + 2,368/2,368 FH2 ISO + FH1 carbins parse with 0 failures; synthetic CI tests pass). |
| **ARCH-13** | **[DONE] Pluggable Vehicle Handling & Tyre Model Interface (`HandlingPolicyConfig`)** | Added zero-overhead per-vehicle `HandlingPolicyKind` (`kForzaHorizon`, `kMotorsport360Hz`, `kMotorsportPirelli`, `kArcadeSimcade`) and `handling_policy_for_game()` in `libs/drive/include/drive/motorsport_sim.h` without altering FH1's physics loop. | `ARCH-01` | L | **Met** (bit-identical `drive_tests` + synthetic policy tests in `multi_game_arch_tests`). |
| **ARCH-14** | **[DONE] Consumables Simulation: Tyre Wear, Thermal Zones, Fuel Burn & Simulation Damage** | Implemented 3-zone Inner/Mid/Outer tyre thermal model, ideal-gas dynamic PSI expansion, progressive tyre wear & grip drop-off, fuel tank mass & burn rate, brake rotor temperature/glow/fade, and 6 mechanical damage channels mapped into `Vehicle::DamageMods` (`libs/drive/src/motorsport_sim.cpp`). | `ARCH-13` | L | **Met** (synthetic 360 Hz stint + pit service tests + live FM3 GPU telemetry verified). |
| **ARCH-15** | **[DONE] Car-to-Car Soft/Rigid Collision, Drafting & Pit-Lane Physics** | Implemented `resolve_multi_car_contacts()`, `compute_field_draft()` slipstream wake cones, and `PitStopController` (pit-lane speed limiter, `.pit` spline autopilot handoff, timed pit-box service) in `libs/drive/src/motorsport_sim.cpp`. | `ARCH-14` | M | **Met** (16-car oval pack contact/draft + full pit-stop cycle tests pass deterministically). |
| **ARCH-16** | **Generalized PI / Virtual-Lap Performance Predictor** | Support both FH1/FH2 database/virtual-lap PI calculation and FM3/FM4 `AI/PerfPrediction/carperfpred.bin` physics-driven PI evaluation so upgraded & tuned cars compute exact retail PI and class letters across all 4 titles. | `ARCH-09`, `ARCH-13`, `RE-10` | M | Stock & upgraded PI values match retail `gamedb.slt` / oracle within ±1 PI across FH1, FH2, and FM3 car corpuses. |

### 3.5 Unified World & Track Architecture (`ARCH-17`–`ARCH-22`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **ARCH-17** | **[DONE] Unified `IWorldBackend` Interface (Open World, Circuit, Point-to-Point)** | Implemented `IWorldBackend` and `ICollisionWorld` (`MeshCollisionWorld` over SIMD BVH4/BVH8 `drive::MeshGround`) in `libs/world/include/world/world_backend.h` + `src/world_backend.cpp`. | `ARCH-01`, `ARCH-06` | L | **Met** (shared by both `OpenWorldBackend` and `CircuitTrackBackend`; synthetic + 3-title corpus pass; FH1 untouched). |
| **ARCH-18** | **[DONE] Generalized Open-World Backend (`OpenWorldBackend` — FH1 & FH2)** | Implemented parameterized `OpenWorldBackend` driven by `WorldManifest` (`make_fh1_colorado_manifest()`, `make_fh2_anthem_manifest()`), loading `.col` lattice (`154×111`), `HEXY` (`104×50`, 2,798 zones), `FPVS` (`0x32`/`0x33`), and `.fiz` collision tiles directly from `shift_vfs` (folder or XGD3 ISO). | `ARCH-17`, `RE-09` | L | **Met** (verified on live FH2 `Anthem` XGD3 ISO in `multi_game_arch_tests --corpus` and `carview --game fh2`). |
| **ARCH-19** | **[DONE] New Circuit-Track Backend (`CircuitTrackBackend` — FM3 & FM4)** | Implemented `CircuitTrackBackend` (`make_fm3_circuit_manifest()`) + FM3 `kind == 4` `.rmb.bin` scenery parser (`libs/fh1data/src/rmb.cpp`) + `TrackSettings.xml` static SH lighting parser + `FPVS 0x18` header reader in `libs/world`. | `ARCH-17`, `RE-09`, `RE-10` | XL | **Met** (verified on FM3 Laguna Seca [61 tiles, 96 `.rmb.bin`, 82k tris] and Maple Valley [75 tiles, 96 `.rmb.bin`, 46k tris] in `carview --game fm3`). |
| **ARCH-20** | **[DONE] Monolithic Circuit `.col` Collision Reader & BVH8 Builder** | Implemented clean-room `fh1::parse_monolithic_col()` in `libs/fh1data/src/collision.cpp` decoding FM3/FM4 inline collision tiles (`32B`/`16B` vertex stride, `32B` triangles + surface IDs) straight into `drive::MeshGround` SIMD BVH4/BVH8. | `ARCH-17`, `RE-09`, `RE-20` | L | **Met** (Laguna Seca 61 tiles / 32,984 tris: BVH8 ground sample `1.55 m` matches `LagunaSeca_00.geo` `1.60 m` within 5 cm; 4/4 wheels grounded). |
| **ARCH-21** | **[DONE] Unified Track Spline, Racing Line & Pit-Lane System (`IRacingLineProvider`)** | Implemented `libs/race/include/race/racing_line_provider.h` + `src/racing_line_provider.cpp` unifying FH1/FH2 `OWTM` `.owt` (`OwtRacingLineProvider`) and FM3/FM4 `MLPDataStart` Z-up `.geo`/`.irt`/`.seg`/`.pit` (`MlpRacingLineProvider`, converted to Y-up game frame with exact lateral `fNormal` half-widths) behind `IRacingLineProvider`. | `ARCH-17`, `RE-10` | M | **Met** (synthetic CI tests + 305/305 FM3 Disc 1 files + LagunaSeca_00 & MapleValley_00 live track alignment verified). |
| **ARCH-22** | **[DONE] Dynamic Trackside Props, Skidmarks, Grass & Smashable Abstraction** | Wired `world::SkidMarkSystem` (asphalt rubber + off-road tyre ruts), `world::ParticleSystem` (slip-driven tyre smoke, dust, collision sparks, backfire), and FH2 smashable Bonus Board 3D props + burst debris directly into `MultiGameGpuHost` & `multi_game_boot.cpp`. | `ARCH-18`, `ARCH-19` | M | **Met** (live skidmarks, smoke plumes, sparks & FH2 bonus boards verified visually on FM3 Le Mans & FH2 Anthem). |

### 3.6 Renderer, Lighting, Sky & Livery Pipeline (`ARCH-23`–`ARCH-28`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **ARCH-23** | **[DONE] Pluggable `ISkyLightingModel` (Baked Track, IBL Multi-TOD, Dynamic 24h Sky)** | Implemented `libs/world/include/world/sky_lighting.h` + `src/sky_lighting.cpp` with `BakedTrackLightingModel` (FM3 `TrackSettings.xml` + `staticCarCubemap.xpr`), `Dynamic24hSkyModel` (FH1/FH2 24h solar arc), and `MultiTodIblLightingModel` (FM4 Morning/Noon/Afternoon/Dusk/Night presets) wired into `MultiGameGpuHost`. | `ARCH-04`, `RE-12` | L | **Met** (synthetic CI tests + live GPU renders on FH2 Anthem and FM3 Laguna Seca pass). |
| **ARCH-24** | **[DONE] Shader-Family Material Mapper (ForzaTech 360 Unified)** | Implemented data-driven per-title `MaterialProfile` tables (`fh1`, `fh2`, `fm3`, `fm4`) in `libs/world/include/world/material_profile.h` + `src/material_profile.cpp` driving GPU car paint/glass/brake/asphalt/curb/grass shading without shader permutation explosion. | `ARCH-23`, `RE-12` | L | **Met** (synthetic CI tests + shader portability check + live FH1/FH2/FM3 GPU renders pass with 0 regressions). |
| **ARCH-25** | **[DONE] Cockpit In-World Render-to-Texture Surface (`DigitalGauges` & Mirrors)** | Implemented `Ui4GpuBridge`, `DigitalGaugeRttHost` (`apps/carview/ui4_gpu_bridge.h/.cpp`), and `MultiGameGpuHost` live 512×128 GPU-resident Rearview Mirror RTT (`set_rearview_mirror` + `build_rearview_mirror_camera` + optical horizontally-mirrored screen-space quad & chrome bezel in Cockpit/Hood/Bumper views) alongside `Showroom` virtual mirror RTT. | `ARCH-04`, `UI-14` | M | **Met** (live GPU FM3 `dash_acu_15_arx01b_08.zip` + 512×128 Rearview Mirror RTT verified at 1280×720 & 2560×1440 HiDPI over Vulkan 1.3 4× MSAA). |
| **ARCH-26** | **[DONE] Showroom, Homespace & Autovista Camera/Room Host** | Generalized multi-game 3D room & showroom boot (`--showroom [room]`, `showroom_manifest()`, `MultiGameShowroomCamera` loading `media/camera.zip` `HomeSpaceCams.xml` + `UICarTargetCameraPresets.xml`, interactive orbit/zoom/preset cycling, and `staticCarCubemap.xpr` IBL) hosting FH2 `uiautoshow`/`uiworkshop`/`uipaintshop` and FM3 `UITrack`/`UIWhite`/`UILivery`/`UIupgrades`. | `ARCH-04`, `ARCH-12` | M | **Met** (FH2 `uiautoshow` and FM3 `UITrack` boot directly from ISO with `HomeSpaceCams.xml` + 26/27 presets + 3-cascade CSM). |
| **ARCH-27** | **[DONE] GPU Virtual-Canvas Livery & 1,000-Layer Vinyl Compositor** | Implemented `cars::livery::LiveryCompositor` (`libs/cars/include/cars/livery_compositor.h`, `src/livery_compositor.cpp`) supporting up to 1,000 layers/side across 6 UV projections, nested `VinylGroup` templates, L↔R mirroring, 2-px seam bleed, analytical shapes + custom stamps, `motorsport`/`horizon`/`gulf` presets, and mipmapped GPU texture upload (`MultiGameGpuHost::set_car_livery_rgba`, `--livery`). | `ARCH-04`, `ARCH-12`, `RE-20` | L | **Met** (`livery_damage_tests`: 1,000 layers @ 1024² in 12.4 ms + live FM3 `FOR_GT_05` GPU showroom PNG verified). |
| **ARCH-28** | **[DONE] Multi-Title Photo Mode & Replay Camera Suite** | Implemented `MultiGamePhotoMode` (`apps/carview/multi_game_photo_mode.{h,cpp}`: free-orbit/dolly/pan/Dutch-tilt/FOV camera, 5 presets, deterministic RGBA filmic grading, HUD-free PNG export) and `MultiGameReplayDirector` (`apps/carview/multi_game_replay_rewind.{h,cpp}`: 20 Hz multi-car recorder, `TrackSegCams.xml` / auto-generated elevated TV broadcast pods, slow-mo/scrub, 5 cameras) wired across FM3 & FH2. | `ARCH-04`, `ARCH-21` | M | **Met** (`photo_mode_tests` + `multi_game_camera_controls_tests` + 2560×1440 HUD-free Photo Mode & TV Broadcast Replay PNGs verified). |

### 3.7 Audio & Video Pipeline Generalization (`ARCH-29`–`ARCH-33`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **ARCH-29** | **[DONE] Multi-Version FMOD Ex `FEV1` Reader (`0x3500`/`0x3700` & `0x4000`)** | Extended `libs/audio/fev` to parse `FEV1` `0x00350000`, `0x00370000`, and `0x00400000` and introduced backend-neutral `IAudioEventBank` / `FevAudioEventBank` seam. | `ARCH-06`, `RE-09` | M | **Met** (39/39 FM3 + 47/47 FH2 ISO + 34/34 FH1 = 120/120 banks parse with 0 errors). |
| **ARCH-30** | **[DONE] Unified Music & Radio Scheduler (MP3 Radio + Loose XMA Soundtrack)** | Implemented `IMusicDirector` / `MultiTitleMusicDirector` (`libs/audio/include/audio/multi_title_audio.h` + `src/multi_title_audio.cpp`) supporting MP3 radio streams and FM3's 79 loose `.xma` soundtrack files via in-process `decode_loose_xma_interleaved()`, resampling, ducking, and live WAV stem mixing (`--audio-out`). | `ARCH-29` | M | **Met** (synthetic tests + live FM3 `99men_100percent.xma` 8.2M-frame decode + non-silent stereo WAV capture verified). |
| **ARCH-31** | **[DONE] Engine, Tyre, Surface & Cockpit Acoustics Calibration Profiles** | Implemented `audio::AudioTitleProfile` (`audio_profile_for_game("fh1"/"fh2"/"fm3"/"fm4"/"demo_arcade")`) calibrating intake/exhaust balance, motorsport gearbox whine, tyre screech threshold, curb rumble, cockpit reverb, and pit-lane ambience in `libs/audio/src/multi_title_audio.cpp`. | `ARCH-29` | M | **Met** (synthetic tests + calibrated FM3 stereo 48 kHz WAV capture verified). |
| **ARCH-32** | **[DONE] Generalized Voiceover & Narration Pipeline** | Implemented `IVoDirector` / `MultiTitleVoDirector` (`libs/audio/include/audio/multi_title_audio.h`) with 4-tier priority queue, preemption, mixer ducking gain, locale fallback chains (`es-mx -> es -> en`), and live subtitle trigger callbacks. | `ARCH-29` | S | **Met** (priority preemption, mixer ducking, and locale fallback verified in `multi_game_arch_tests`). |
| **ARCH-33** | **[DONE] Pluggable FMV Decoder (`WMV9`, `Bink 1 .bik`, Future `Bink 2 .bk2`)** | Implemented `IVideoDecoder`, `Bink1VideoDecoder` (clean-room `BIK*`/`KB2*` header + frame-index parser), and `WmvAsfVideoDecoder` (clean-room ASF/WMV9 header & stream parser) in `libs/audio/include/audio/video_decoder.h` + `src/video_decoder.cpp`. | `ARCH-04` | M | **Met** (synthetic Bink1/WMV9 tests + 19/19 FH2 ISO `.wmv` and 9/9 FM3 `.bik` retail videos parsed in `--corpus`). |

### 3.8 Gameplay Systems, Career & Persistence Separation (`ARCH-34`–`ARCH-39`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **ARCH-34** | **[DONE] Core `RaceDirector` & Multi-Mode Rules Engine** | Implemented title-agnostic `race::RaceDirector` (`libs/race/include/race/race_director.h` + `src/race_director.cpp`) supporting all 8 modes (`Circuit`, `PointToPoint`, `TimeTrial`, `Drag`, `Drift`, `Showcase`, `Elimination`, `HeadToHead`), 2-wide staggered grid builder, dirty-lap tracking, drag/drift scoring, and live standings. | `ARCH-01`, `ARCH-21` | L | **Met** (all 8 modes + live 8-car FM3 Laguna Seca/Maple Valley/Tsukuba GPU races verified). |
| **ARCH-35** | **[DONE] Generalized Racing AI Framework (`IRacingAiBrain`)** | Implemented `race::IRacingAiBrain` and `UnifiedSplineAiBrain` (`libs/race/src/race_director.cpp`) with curvature-limited speed profile, backward braking pass, pack overtaking avoidance, and pit-stop trigger consuming any `IRacingLineProvider` (`OWTM` `.owt` or `MLPDataStart` `.geo`/`.seg`/`.pit`). | `ARCH-21`, `ARCH-34` | L | **Met** (16-car synthetic pack + 8-car FM3 circuit GPU races run cleanly with 0 pileups/NaNs). |
| **ARCH-36** | **[DONE] Unified Garage, Full Tuning Setup & Upgrade Catalog** | Implemented `drive::MotorsportTuning` (`apply_tuning_to_car_params()`, `serialize_tuning()`, `parse_tuning()`) covering cold tyre PSI, final drive + 6 gears, camber/toe/caster, ARBs, springs, ride height, rebound/bump damping, front/rear downforce, brake bias/pressure, and accel/decel/center diff. | `ARCH-09`, `ARCH-13` | M | **Met** (round-trip persistence + measurable vehicle telemetry/acceleration delta verified in CI). |
| **ARCH-37** | **Open-World Activity Framework (`shift_activities`)** | Generalize `libs/freeroam` into a data-driven open-world activity engine (collectible boards/signs, barn finds, speed traps/zones, road discovery, skill chains, roaming AI/drivatars, destination hubs/car meets, bucket-list/challenge triggers) parameterized by `games/fh1` and `games/fh2`. | `ARCH-03`, `ARCH-18` | M | FH1 freeroam tests pass unchanged; framework accepts FH2's 150 bonus boards, 10 barn finds, 30 bucket lists, and 6 hubs as pure configuration. |
| **ARCH-38** | **[DONE] Title-Scoped Career Save Format & Legacy Importer Plugin API** | Added `profile::profiles::resolve_title_save_paths()` isolating per-title saves under `games/<id>/saves/default` (with automatic FH1 legacy fallback) and `IProfileImporter` plugin seam in `libs/profile/include/profile/profile_importer.h`. | `ARCH-02`, `RE-14` | M | **Met** (synthetic isolation + legacy fallback tests pass in `multi_game_arch_tests`). |
| **ARCH-39** | **[DONE] Multi-Title Mod Overlay & Native Mod API (`shift_mod_api` v2)** | Added optional `game_id` manifest targeting (`mod.toml` / `mod.txt`) and `active_game_id` filtering in `cars::modmgr::resolve()` preserving full FH1 legacy mod compatibility while preventing cross-title leakage. | `ARCH-05`, `ARCH-09` | S | **Met** (synthetic `fh1`/`fh2`/`fm3` mod scoping tests pass in `multi_game_arch_tests`). |

### 3.9 Multi-Game Launcher, Cross-Platform Packaging & CI (`ARCH-40`–`ARCH-44`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **ARCH-40** | **[DONE] Multi-Game Library UI in `shift-launcher`** | Implemented `launcher::GameLibrary` (`apps/launcher/game_library.h/.cpp`) with folder auto-discovery for FH1, FH2 (+ TU2), FM3 (Disc 1 + Disc 2), and FM4 (Disc 1 + Disc 2 + TU + DLC dir), persisted Disc 2/TU/DLC & Profile Import status in `games_library.ini`, one-click Career Menu (`--menu main`) & Quick Race launch arg builders, and crisp 2×2 FH1/FH2/FM3/FM4 cards in `launcher_ui.cpp`. | `ARCH-02`, `ARCH-07`, `ARCH-38` | L | **Met** (`launcher_tests` passes + 1280×720 & 2560×1440 HiDPI `shift-launcher --demo --screenshot` visually verified). |
| **ARCH-41** | **[DONE] Android Multi-Game `SetupActivity` & Storage Manager** | Extended `libs/setup` (`title_fingerprint.{h,cpp}`, `title_storage.{h,cpp}`), Android JNI (`android_setup_jni.cpp` / `SetupBridge.java`), `LauncherSettingsStore.java`, `SetupActivity.java`, and `DriveActivity.java` with FH1/FH2/FM3/FM4 ISO & directory fingerprinting, Disc 2 STFS installation, segmented multi-game selector, and strictly isolated `<base>/games/<id>/{saves,cache,bakes,config}` storage roots. | `ARCH-07`, `ARCH-40` | M | **Met** (`android_standalone_tests` verifies multi-game detection, pairwise storage isolation, and JNI contract parity). |
| **ARCH-42** | **[DONE] WebGPU / WASM Multi-Game OPFS Support** | Extended `apps/carview/webgpu/web_bridge.{h,cpp}` and `site/play/{index.html,play.css,play.js}` with FH1/FH2/FM3/FM4 title selector tabs, dropped-ISO title auto-fingerprinting, and isolated per-title OPFS roots (`/shift-opfs/games/<id>/`) while keeping desktop builds unaffected. | `ARCH-02`, `ARCH-07` | M | **Met** (`android_standalone_tests` verifies OPFS isolation + `node --check site/play/play.js` + `site/build.py --offline` clean). |
| **ARCH-43** | **[DONE] Multi-Title Corpus & Synthetic CI Test Matrix** | Parameterized `multi_game_arch_tests` & `ui_runtime_tests` (`--corpus` skipping with exit code `77` when unset) across `SHIFT_FH1_ROOT`/`SHIFT_GAME_ROOT`, `SHIFT_FH2_ISO`, and `SHIFT_FM3_ROOT` while keeping all 90 CI test suites (`ctest -LE corpus`) 100% synthetic and fast (<30 s). | `ARCH-06`, `ARCH-09` | M | **Met** (90/90 synthetic CI suites + unified 3-title `--corpus` sweep pass with 0 failures). |
| **ARCH-44** | **[DONE] Documentation Site Multi-Game Architecture & Player Guides** | Updated `site/pages/` (all 12 pages) and `site/features.toml` documenting FH1, FH2 (360 + TU2), FM3 (Disc 1 + Disc 2), FM4 bring-up status, `demo_arcade`, zero-extraction ISO/STFS VFS mounting (`--disc2`, `--tu`), `StringTableResolver`, `MultiGameShell`, Rearview Mirror RTT & 3D `DigitalGauges`, audio/FMV decoders, and platform matrices. | `ARCH-40` | S | **Met** (`python site/build.py --offline` builds 12 pages and verifies all internal links & anchors with 0 broken). |

---

## 4. Future-Readiness Track: Xbox One ForzaTech & Non-Forza Racing Games (`FUT-*`)

These items ensure **nothing** built for FH2/FM3/FM4 hardcodes 360-era or Turn-10-only assumptions, and define the staged on-ramp for the next generation of ports.

### 4.1 Xbox One ForzaTech Readiness (`FUT-01`–`FUT-10`)
*(Informed by empirical inspection of Xbox One ForzaTech packages: UWP/XVD `Mount/media/`, `.minizip`, `.swatchbin`, `.modelbin`, `.plib`/`.lightdb`/`.lightrtudb`, `hdrskies/`, `weather/`, `FMOD Studio .bank`, `Bink 2 .bk2`, `drivatarglobalcache`, `gamedb.slt`.)*

| ID | Item | Architectural Seam / Work Needed | Dependencies | Size | Readiness Gate |
| --- | --- | --- | --- | :-: | --- |
| **FUT-01** | **64-Bit Little-Endian & XVD/UWP Container VFS Plugin** | Add `XvdContainer` / `UwpMount` + `.minizip` / LZ4-Zstd archive readers to `shift_vfs` (`ARCH-05`), ensuring all core asset loaders are endian-neutral (`ByteReader` configurable LE/BE). | `ARCH-05`, `ARCH-08` | M | Synthetic LE archive + `.minizip` tests pass; zero big-endian assumptions in `shift_core`. |
| **FUT-02** | **`.swatchbin` Texture Codec (DXGI BC1–BC7 + HDR BC6H)** | Add `swatchbin` decoder to `ITextureCodec` supporting XB1/PC DXGI block-compressed formats (BC4, BC5, BC6H, BC7, sRGB/linear, texture arrays, cubemaps, streaming mip tails) into `shift_rhi`. | `ARCH-08` | M | Synthetic `.swatchbin` BC1–BC7 + BC6H upload passes on Vulkan, Metal, DX12, WebGPU. |
| **FUT-03** | **`.modelbin` / `.carbin` v2 Geometry & Material Loader** | Create `formats/forzatech_xb1` module reading XB1 little-endian `.modelbin` / `.carbin` v2 meshes, PBR material swatches (albedo, metalness, roughness, clearcoat, normal, AO), and Forzavista animation rigs into canonical `VehicleMeshAsset`. | `ARCH-12`, `FUT-02` | L | Synthetic `.modelbin` loads cleanly into `shift_render` PBR car shader. |
| **FUT-04** | **XB1 Open-World & Circuit World Format (`.plib`, `.lightdb`, `.lightrtudb`, `.track`)** | Design `IWorldBackend` extension for XB1 streaming libraries (`.plib` prop libraries, `.lightdb`/`.lightrtudb` precomputed/runtime lighting databases, `.track`, `.deform_ban` deformable terrain/snow/mud maps). | `ARCH-17`, `ARCH-23` | XL | Format spec & prototype loader render an XB1 track/world sector into `WorldGpu`. |
| **FUT-05** | **Full Physically Based Rendering (PBR) Car & World Material Pipeline** | Extend `shift_render` shaders with a dedicated metallic-roughness PBR + multi-lobe car clearcoat + wet-surface roughness/puddle darkening path alongside legacy 360 shading profiles. | `ARCH-24`, `FUT-02` | L | PBR material validation sphere & wet/dry asphalt transition pass visual/shader-portability checks. |
| **FUT-06** | **Dynamic Weather, Wetness, Puddles & Seasons System** | Extend `ISkyLightingModel` (`ARCH-23`) and `ITyreModel` (`ARCH-13`) with dynamic rain/storm/snow precipitation, `hdrskies/` time-lapse sky domes, animated screen/windshield raindrops + wipers, standing-water puddle hydroplaning, dynamic grip interpolation (dry↔damp↔wet↔snow/ice), and seasonal foliage/terrain swaps. | `ARCH-13`, `ARCH-23`, `FUT-05` | XL | Synthetic dry→rain→puddle test smoothly shifts sky, road reflections, wiper animation, and tyre hydroplaning grip. |
| **FUT-07** | **FMOD Studio `.bank` Audio Backend (`audio/fmod_studio`)** | Implement clean-room FMOD Studio `.bank` / `.strings.bank` container parser (RIFF `FSB5` Vorbis/FADPCM/PCM + Studio event/parameter/bus metadata) behind `IAudioEventBank` (`ARCH-29`). | `ARCH-29` | L | Parses XB1 `.bank` headers & plays decoded `FSB5` engine/SFX streams on Shift Engine's lock-free RT mixer. |
| **FUT-08** | **Bink 2 (`.bk2`) Video Decoder Integration** | Wire FFmpeg's Bink 2 / fallback decoder into `IVideoDecoder` (`ARCH-33`) for XB1 Forza intro and showcase movies. | `ARCH-33` | S | Decodes synthetic/local `.bk2` video + audio stream with A/V sync. |
| **FUT-09** | **XB1 UI Runtime Seam (Scaleform GFx / HTML-Gameface UI5)** | Keep `IUiRuntime` (`UI-01`) clean so Scaleform SWF/GFx or newer ForzaTech UI5/HTML-based frontends plug into `shift_ui` without altering `shift_runtime` or `shift_render`. | `UI-01` | L | Mock non-Anark `IUiRuntime` plugin passes full screen-stack, input-routing, and audit-harness tests. |
| **FUT-10** | **Drivatar Local Cache & Offline Roster Adapter** | Support reading XB1 `drivatarglobalcache` / AI driver behavior profiles (aggression, braking point variance, overtake style, livery assignment) into `IRacingAiBrain` offline without Xbox Live. | `ARCH-35` | M | AI field exhibits differentiated per-driver aggression/line profiles driven by data tables. |

### 4.2 Non-Forza Racing Game Readiness (`FUT-11`–`FUT-20`)
*(Scoped strictly to racing games: e.g., sim racers, arcade street racers, rally/off-road racers, combat/boost racers — Project Gotham, Midnight Club, Burnout, Need for Speed, DiRT/GRID, Gran Turismo, Test Drive Unlimited, Blur, Split/Second.)*

| ID | Item | Architectural Seam / Work Needed | Dependencies | Size | Readiness Gate |
| --- | --- | --- | --- | :-: | --- |
| **FUT-11** | **Non-SQLite Catalog & Metadata Providers (`ICatalogProvider`)** | Ensure zero core engine modules assume `gamedb.slt` exists. Support XML, JSON, INI, binary table, and custom struct-array car/track/event catalogs through `ICatalogProvider`. | `ARCH-09` | M | Synthetic JSON-backed non-Forza test cartridge boots full showroom, race, and garage with no SQLite file. |
| **FUT-12** | **Arcade & Simcade Handling Plugin Suite** | Add modular vehicle-physics extensions to `shift_drive` (`ARCH-13`) that non-Forza racers require: arcade drift-angle lock/assist, nitrous/boost tanks & recharge mechanics (near-miss/drift/oncoming/drafting), slipstream slingshot, stunt/air-control torque, crash-cam/takedown impact detection, and simplified 4-wheel raycast arcade suspensions. | `ARCH-13`, `ARCH-15` | L | Synthetic arcade-racer test cartridge runs deterministic boost/drift/near-miss physics at 120–360 Hz. |
| **FUT-13** | **Generic Coordinate-System & Unit Normalization Layer** | Formalize a canonical engine coordinate convention (right-handed or left-handed Y-up meters, documented explicitly) with automatic handedness/up-axis/unit transform adapters at `IVehicleAssetLoader`, `IWorldBackend`, and `IRacingLineProvider` boundaries so games authored in Z-up, centimeters, or opposite handedness import cleanly without duplicating shaders or physics math. | `ARCH-12`, `ARCH-17` | S | Synthetic Z-up & flipped-handedness track/car test passes collision, camera, and rendering parity checks. |
| **FUT-14** | **Generic Track/World Importer Contract (Heightfield + Spline Road + Arbitrary Mesh)** | Ensure `IWorldBackend` and `ICollisionWorld` support non-Forza world representations: heightfield terrains with splatmaps, procedural spline-extruded roads, sector/chunk streaming grids, and arbitrary indexed triangle-mesh tracks (e.g., RenderWare, EGO, Chameleon, GT formats) without needing `FPVS`/`HEXY`/`.fiz`. | `ARCH-17`, `ARCH-20` | M | Synthetic heightfield + spline-road + custom-mesh track loads, streams, collides, and renders via `WorldGpu`. |
| **FUT-15** | **Generic Vehicle Skeleton & Articulation Contract** | Generalize `VehicleMeshAsset` beyond Forza's fixed part-slot IDs: support arbitrary named bone/part hierarchies (detachable bumpers/doors/hoods, pop-up headlights, motorcycle lean/fork compression/rider IK, open-wheel exposed suspension wishbones, monster-truck/rally long-travel suspension, animated spoilers/exhaust flaps). | `ARCH-12` | M | Synthetic open-wheel + animated-wing + pop-up-headlight test vehicle articulates cleanly in showroom and drive. |
| **FUT-16** | **Non-Forza Audio Backend Seams (Wwise, XACT, Custom Bank/Stream)** | Keep `shift_audio` RT mixer strictly decoupled from FMOD concepts (`IAudioEventBank` + `IEngineSynthSource`), allowing Wwise `.bnk`/`.wem`, Xbox 360 XACT `.xwb`/`.xsb`, Criterion/EA SNS/ASF, or standard OGG/Opus/WAV sample packs to drive engine pitch/load loops, SFX, and dynamic music. | `ARCH-29`, `ARCH-30` | M | Synthetic WAV/Opus sample-bank plugin drives full engine synth + collision SFX + music on RT mixer. |
| **FUT-17** | **Non-Forza UI Runtime & HUD Composition Seams** | Support registering external UI runtimes via `IUiRuntime` (Scaleform GFx/SWF, Xbox 360 XUI `.xur`/`.xui`, Flash-like vector trees, or declarative JSON/retained HUD layouts) using Shift Engine's shared GPU 2D/3D batched renderer, glyph atlas, and `tools/ui-parity-diff.py` harness. | `UI-01`, `RE-28` | M | Declarative non-Anark test HUD renders and passes `ui-parity-diff.py` at 1280×720 and 4K. |
| **FUT-18** | **Flexible Progression, Economy & Event-Mode Plugin Hooks** | Decouple `shift_race` and `shift_profile` from Forza-specific currency/PI/wristband assumptions: allow custom scoring systems (kudos/style points, reputation/heat/police pursuit meter, takedown count, championship points, license tests, sponsor goals) via `IGameModule` hooks. | `ARCH-34`, `ARCH-38` | M | Synthetic "Kudos / Boost / License Test" mode passes headless race & profile persistence tests. |
| **FUT-19** | **Multi-Platform Disc & Archive Setup Extensions** | Keep `shift_setup` container-agnostic so future ports can add PS2/PS3/GC/Wii/PC/Xbox-Original container extractors (ISO9660/UDF, PS3 PKG/PSARC, PC loose/BIG/VIV/BND2) alongside XISO/STFS/XVD. | `ARCH-07`, `ARCH-08` | S | Plugin registration API documented and verified with synthetic ISO9660 test fixture. |
| **FUT-20** | **[DONE] Synthetic Non-Forza Racing Reference Cartridge (`games/demo_arcade`)** | Built 100% synthetic, zero-copyright, zero-ForzaTech, zero-SQLite arcade racing cartridge (`games/demo_arcade`: `DemoArcadeGameModule`, `DemoArcadeJsonCatalog`, `DemoArcadeWorldBackend` procedural oval + BVH8 collision, `HandlingPolicyKind::kArcadeSimcade` 4-car AI race, procedural WAV synth profile) continuously verified in CI (`multi_game_arch_tests`). | `FUT-11`–`FUT-18` | M | **Met** (runs headlessly in `ctest -LE corpus`, proving Shift Core has zero hidden ForzaTech dependencies). |
