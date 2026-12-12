# Forza Horizon 2 (Xbox 360) — Behavioral & Format Delta Specification (`FH2-04`)

> Historical implementation notes. Confirm behavior against matching TU2 code and mounted records under the [FH2 plan](../FH2.md). See [FH2_CENSUS.md](FH2_CENSUS.md) for container layouts.

---

## 1. `gamedb.slt` Schema & Unit Scaling Deltas

FH2's `Media/db/gamedb.slt` is a **strict table superset** of FH1: all **221** FH1 tables remain intact (only 10 shared tables add columns; 0 columns are removed), and **39 new tables** are added (`260` tables total) for Road Trips (`RoadTrips`, `RoadTripLocations`, `DestinationEvents`), Perks (`Perks`), divisions (`CarBuckets`), challenges (`CarChallenges`), Barn Finds (`BarnfindCars`), multi-stage series (`Campaigns`, `MultiStageSeriesEvents`, `Wristbands`, `SponsorshipDeals`), and upgraded physics (`List_NAEngineUpgradeTorque`, `List_TireBrand`, `OptionalRallyUpgrades`).

All **716 / 716** `EventRestrictions` rows decode via `shift::data::restriction_rules_fh2()`.

### 1.1 Unit Normalization & Field Decoding (`libs/catalog/src/racing_catalog.cpp`)

Several numeric columns in `Data_Car` use compact ForzaTech internal units that must be normalized to SI / gameplay units when populating `CatalogCar` and `CatalogCarPhysics`:

| Column / Table | Raw Retail Encoding | Shift Engine Normalization | Notes |
| --- | --- | --- | --- |
| `Data_Car.CurbWeight` | 100-kg units (`1.0 < raw < 100.0`, e.g. `14.22`) | `raw * 100.0` → kg (`1422 kg`) | Values `>= 300.0` are treated as already in kg |
| `Data_Car.PerformanceIndex` | Normalized real `[0.0, 1.0]` (`raw <= 1.5`) | `clamp(round(raw * 999.0), 100, 999)` | Integer PI values `> 1.5` pass through unchanged |
| `Data_Car.SimPeakPower` | 100-W (hectowatt) units (`20.0 < raw <= 25000.0`) | `raw * 0.1` → kW (clamped `[45, 1200]`) | Values `> 25000.0` (watts) scale by `0.001` |
| `Data_Car.SimPeakTorque` | 100-N·m units (`raw < 30.0`) | `raw * 100.0` → N·m (clamped `[80, 1800]`) | Values `>= 30.0` pass through as N·m |
| `Data_Car.SimRedlineAngVel` | Angular velocity in rad/s (`100.0 < raw < 2000.0`) | `raw * 60.0 / (2 * pi)` → RPM (clamped `[4500, 11500]`) | `rev_limit_rpm = redline_rpm + 350.0`; falls back to `SimPeakAngVel * 1.12` if absent |
| `Data_Car.DriveTypeID` | Integer enum (`1`, `2`, `3`) | `1 → FWD (0)`, `2 → RWD (1)`, `3 → AWD (2)` | Unmapped values default to RWD (`1`) |
| `Combo_Colors.RGB` | Packed 24-bit integer or hex string `0x00RRGGBB` | `r = ((v >> 16) & 0xFF) / 255`, `g = ((v >> 8) & 0xFF) / 255`, `b = (v & 0xFF) / 255` | Queried per car ordered by `Sequence ASC`; carries `Metallic` finish flag |
| `List_Cylinders` / `List_Aspiration` | Lookup IDs (`CylinderID`, `AspirationID`) | Resolves `(cylinder_count, is_rotary)` (incl. 2R/3R/4R rotaries) and aspiration char (`'N'`, `'T'`, `'S'`) | Feeds FH2's 970-bank engine audio signature matcher |
| `OffRoad*Scale` columns | `OffRoadEnginePowerScale`, `OffRoadFrontWheelGripScale`, `OffRoadRearWheelGripScale` | Clamped to `[0.35, 1.50]` | Combined with `Fh2OffRoadSurfaceProfile` (asphalt, cobblestone, dirt, gravel, grass, vineyard field, mud, sand, shallow water) for cross-country dynamics |

---

## 2. Anthem World & Shader Deltas

### 2.1 Streaming Container & Spatial Index Deltas

| Subsystem | FH1 (Colorado) | FH2 (Anthem, Xbox 360) | Engine Handling |
| --- | --- | --- | --- |
| PVS container | `FPVS` version `0x32` | `FPVS` version **`0x33`** | Unified parser in `fh1data` accepting `0x32` and `0x33` |
| Hex grid | `HEXY` `0x65` | `HEXY` `0x65` (`104 × 50`) | `OpenWorldBackend` 2-ring hex zone streaming |
| Collision lattice | `.col` + `.fiz` | `154 × 111` `.col` + **28,888** `.fiz` tiles | Random-access XMem LZX decompression directly from 3.18 GB `bin.zip` inside 8.7 GB ISO |
| `bin.zip` packaging | Standard ZIP | **3.18 GB** multi-part-flagged ZIP + `0x1123` extra field | `StreamingZipArchive` resolves 64-bit offsets via `0x1123` without full extraction |

### 2.2 `Sumo_Marker*`, `LIGHT_POLLUTION` & `DIFF_GLOW` Additive Beacons

- Sumo Digital's Xbox 360 `Anthem` build places world-space festival/event marker geometry (`Sumo_Marker*`), skyward glow columns (`LIGHT_POLLUTION` / `lightpollution`, `skybeam`, `lightbeam`, `marker_beam`, `festival_beam`), and proxy occluders in the PVS stream.
- In `libs/world/src/world_backend.cpp` (`skipped_visual_object`), non-showroom open-world streaming filters out `sumo_marker`, `light_pollution`, `lightpollution`, `marker_beam`, `festival_beam`, `skybeam`, `lightbeam`, `lightcone`, `lightshaft`, `searchlight`, `godray`, `beacon_beam`, `flare_cone`, and `volumetric` proxy meshes so opaque/unblended placeholder cones do not obscure the Mediterranean sky.
- True `DIFF_GLOW_*` glow cards remain routed to `Blend::kAdditive` as static unlit additive emitters (kept distinct from vertically scrolling waterfall foam cards).

### 2.3 Water Shaders (`SEA_ANIM` & `LAKE_ANIM`)

- Unlike Colorado's inland lakes (`LAKE_ANIM_*`), Anthem's Mediterranean coast introduces **`SEA_ANIM*`** shader effects alongside `LAKE_ANIM*`.
- `classify_material_flags()` assigns `kMatWater` whenever `SEA_ANIM`, `LAKE_ANIM`, `H_WATER`, or `WATER_SURF` is present (and excludes road/terrain/wall/bridge/building meshes from keyword heuristics).
- `world_vert.glsl` and `world_frag.glsl` drive dual scrolling normal maps blended with Photoshop Overlay, real-time vertex wave height displacement, and FH2's Riviera `MaterialProfile` palette (`water_deep_rgb = {0.02, 0.18, 0.34}`, `water_shallow_rgb = {0.08, 0.46, 0.54}`, `water_foam_strength = 0.80`).

### 2.4 Night Emissive & 3-Layer Terrain Blending (`H_DIFF_SPEC_DAYNIGHTEMISSIVE_2`, `TEXEMISSIVE`, `H_VBLND3_*_SUMO`)

- **Day/Night Emissive Shaders:** Anthem streetlights, villa windows, coastal promenades, and festival signage use **`H_DIFF_SPEC_DAYNIGHTEMISSIVE_2`** and **`TEXEMISSIVE`** effects. `classify_material_flags()` maps `DAYNIGHTEMISSIVE`, `TEXEMISSIVE`, `H_DIFF_EMISSIVE`, `H_INT_DIFF_EMISSIVE`, and `_EMISSIVE` tokens to `kMatEmissive`, modulated by `TimeOfDayA.xml`'s `switch_on_lights` curve and FH2's elevated `night_emissive_boost = 1.45` (vs. FH1's `1.35`).
- **3-Layer Sumo Vertex Blending (`H_VBLND3_*_SUMO`):** Sumo Digital extended FH1's `H_VBLND` / `H_VBLND2` vertex-color blend shaders with `H_VBLND3_*_SUMO` 3-layer terrain/road blends (layer A, `Blend_B`, `Blend_C` weighted by vertex color channels) for Mediterranean cliff faces, olive groves, vineyard shoulders, and coastal road aprons, handled through `world_frag.glsl`'s `kFlagVertexBlend | kFlagLayerC` path and FH2's warm olive/limestone `MaterialProfile` (`grass_albedo = {0.28, 0.47, 0.20}`, `gravel_albedo = {0.66, 0.56, 0.40}`).

### 2.5 Disc 16³ BGRA8 Color Grading LUTs & `PostProcessingZones_Safe.xml`

- `Media/Tracks/Anthem/ColorGradingLookup.dds` and `ColorGradingLookup_Night.dds` are **16,512-byte** uncompressed 3D volume DDS files (`128`-byte header + `16 × 16 × 16 × 4` BGRA8 texels).
- `MultiGameGpuHost` parses both files via `world::parse_dds_3d_lut_rgba16()` and binds them alongside `Media/Tracks/Anthem/Ribbon_00/PostProcessingZones_Safe.xml` polygon regions and `Media/dynamicpost.zip` overrides.
- Each frame, `world::PostZoneBlender` identifies the active polygon zone at the player's `(x, z)` coordinate and `world::ColorLut16::blend()` interpolates between the zone's day and night 16³ LUTs using `TimeOfDayA.xml`'s `day_color_grade` and `night_color_grade` weights before smooth temporal crossfading via `world::ColorLutBlender`.

### 2.6 Mediterranean Coastal Sea-Level Calibration

- Because `Anthem` features open Mediterranean ocean horizons extending beyond streamed `.rmb.bin` coastal tiles, `apps/carview/multi_game_boot.cpp` calibrates an infinite ocean plane relative to the lowest sampled road altitude:
  - `sea_level_y = std::min(-0.6f, float(min_road_y) - 2.4f)`
  - Passed to `MultiGameGpuHost::set_ocean_plane(true, sea_level_y, {0.04f, 0.24f, 0.42f})` so coastal highways (Nice promenade, Castelletto harbor, Amalfi-inspired cliffs) never flood while distant bays maintain an unbroken Riviera water surface.

### 2.7 Showroom 10 m `.fiz` Bounding Shell vs. Studio Floor Grounding

- In FH2's showrooms (`uiautoshow`, `uiworkshop`, `uipaintshop`), `0.fiz` is a 48-triangle bounding hull whose roof/canopy sits around `y ≈ 10 m` above the actual visual studio floor (`y ≈ 0 m`).
- A naive downward collision raycast against `0.fiz` returns `floor_y_ > 2.5 m`, suspending the car on the studio ceiling.
- `OpenWorldBackend` resolves this in `libs/world/src/world_backend.cpp`: when `manifest_.is_showroom` is true and `floor_y_ > 2.5f`, it checks `try_compute_showroom_floor_y(visual_batches_, ..., floor_y_ - 0.85f, floor_y_ + 0.85f)`. Finding no visual floor near the `.fiz` hit, it probes `[-2.0f, 2.5f]` for the true visual studio floor, rebuilds a flat collision plane at `low_studio_floor`, and spawns the car at `{0.0f, floor_y_ + 0.35f, 0.0f}`.

---

## 3. Audio Deltas

### 3.1 970-Bank Engine Signature & Marque Scoring vs. FH1 Direct Naming

- **FH1 Baseline:** Engine banks map directly by vehicle media name under `cars/Engines/<car>`.
- **FH2 Delta:** `Media/audio/cars/Engines/Soundbanks/LOD1/` contains **970** shared/pooled `.fsb` banks named `<Cyl>[R]<N|T|S><Tier>_<Code>_<EngAmb|Exh|Int>.fsb`.
- `score_fh2_engine_bank_candidate()` (`apps/carview/multi_game_audio_host.h`) ranks all candidate banks for any vehicle using `gamedb.slt`'s `List_Cylinders` and `List_Aspiration` metadata:
  1. **Path priority:** `cars/engines/` (`+220`), `cars/exhnoise/` (`+140`), penalizing `/superchargers/`, `/turbo/`, `/gearbox/`, `/transmission/` (`-120`).
  2. **Role preference:** Player exterior ambient `_EngAmb` (`+45`) and exhaust `_Exh` (`+40`) preferred over interior `_Int` (`+15`); `Traffic_*` banks heavily penalized (`-400`) for player cars.
  3. **Powertrain signature (`<Cyl>[R]<N|T|S>`):** Exact cylinder count + rotary flag + aspiration match (`+600`); cylinder+rotary match with differing aspiration (`+220`); mismatch (`-250`).
  4. **Vehicle & model affinity:** Full `media_name` substring (`+1000`), exact engine code match (`+350`), token/3-digit model number match (`+240..+320`), 4-digit year match (`+40`).
  5. **Marque & engine-family affinity (`+180`):** Maps manufacturer/engine lineages when the exact car slug is absent (e.g., `FER_Enzo_02 → 12N2_F365_Exh.fsb`, `MAZ_RX7_97 → 2RN3_FBRX7_EngAmb.fsb`).

### 3.2 6-Station Radio, 85-Track `Radio_Music.lst` & VO Ducking

| Aspect | FH1 (Colorado) | FH2 (Southern Europe) |
| --- | --- | --- |
| Radio stations | 3 (`Horizon Bass Arena`, `Horizon Pulse`, `Horizon Rocks`) | **6** (`Horizon Pulse`, `Horizon Bass Arena`, `Horizon XS`, `Hospital Records`, `Ninja Tune`, `Innovative Leisure`) + festival cues (`Autoshow`, `PaintShop`, `PreRace`) |
| Track manifest | Bank/FEV station tables | `Radio_Music.lst` indexing **85** licensed tracks in `Radio_Music.fsb` (parsed line-for-line in `live_multi_title_mixer.cpp`; `blank*` placeholder subsounds skipped) |
| Station token mapping | `Radio1`/`Radio2`/`Radio3` | Directory & token mapping (`r1`/`pulse`, `r2`/`bassarena`, `r3`/`xs`, `r4`/`hospital`, `r5`/`ninja`, `innovative`, plus `r6`/`levante` compatibility) |
| Audio mix profile | Open-world Colorado mix | `engine_intake_gain = 1.02`, `engine_exhaust_gain = 1.08`, `gearbox_whine_gain = 0.14`, `music_default_gain = 0.42`, `vo_duck_gain = 0.35` (`-8 dB` VO/Skill Song ducking) |
| Localized VO overlay | Base disc VO | Base `Radio_VO_EN.fsb` + `SatNav_EN.fsb` (ANNA / Ben & Ashley) + TU2 10-language `Audio/VO/TU1_VO_<LOC>_Stream.fsb`/`.fev` |

---

## 4. Career & Gameplay Deltas (`games/fh2/`)

FH2 replaces FH1's linear Wristband-gated festival hub progression with the **Horizon Road Trip** loop across Southern Europe:

| Feature | FH1 (Colorado) | FH2 (Southern Europe / Anthem) | Shift Engine Implementation |
| --- | --- | --- | --- |
| **Opening Sequence** | SRT Viper GTS drive → Volkswagen Corrado VR6 starter | Intro FMVs (`Forza_Intro.wmv`, `PressStart.wmv`, `ToneVideo.wmv`) → **`LAM_Huracan_15`** arrival drive to Festival → **3-car starter trio** choice (`CHE_CamaroSS_69` C539, `BMW_Z4_11` B662, `TOY_SupraRZ_98` B611) → `FestivalArrive.wmv` Road Trip briefing | `Fh2OpeningSequence` (`games/fh2/src/fh2_session.cpp`) |
| **World Structure & Hubs** | Single central Horizon Festival hub + outposts | **6 Destination Hubs** (`Nice`, `Sisteron`, `Montellino`, `Castelletto`, `San Giovanni`, `Saint-Martin`) linked by guided Road Trip convoys | `Fh2RoadTripDirector` (`games/fh2/src/fh2_road_trip.cpp`) |
| **Championships** | Individual single races per wristband tier | Castelletto set 1 requires four distinct eligible podiums. Improving a best place does not add a second trophy. Resolve each set from mounted data. | Legacy stage points describe standings. See [qualification evidence](../backlog/FH2_PORTING_TOOLING.md#original-castelletto-runs-and-progression). |
| **Bucket Lists & Car Challenges** | Festival PR Stunts / Star Showdowns | **30 Bucket Lists** (`Bucket_Challenges_StartEnd_Locations.xml`, `bucketlist_activations.xml`: `Speed`, `SkillScore`, `TimeToDestination`, `Drift`, `NearMiss` in loaner hero cars) + **136** per-car XMLs (`carchallenges.zip`) | `Fh2BucketListSession`, `Fh2CarChallengeRunner` (`games/fh2/src/fh2_challenges.cpp`) |
| **Perks & Wheelspin** | Popularity rank & sponsorship tiers only | **5×5 Perks grid** (25 perks, orthogonal adjacency from center root `id=12`, Skill Point costs; unlocks Fast Travel Anywhere, Upgrade/Autoshow discounts, XP/CR/Skill Chain bonuses) + deterministic seeded **Horizon Wheelspin** on level-up + Wristbands + Sponsorship Deals | `Fh2PerksTree`, `Fh2ProgressionSystem` (`games/fh2/src/fh2_progression.cpp`) |
| **Bonus Boards & Fast Travel** | 100 Upgrade Discount signs | **150 Bonus Boards** (**100** XP + **50** Fast Travel); Fast Travel cost scales linearly `round(base_cost * (1 - smashed / 50))` down to **`0 CR`** at 50/50 | `Fh2CollectiblesSystem` (`games/fh2/src/fh2_collectibles.cpp`) |
| **Barn Finds** | 9 Colorado Barn Finds | **10 Barn Finds** (`barnfinds.xml` + `Barn_Find_01..10.wmv`) progressing through a 7-state lifecycle (`NotSpawned → Pending → Rumour → Found → Restoring → Ready → Collected`) driven by distance and trigger radius | `Fh2CollectiblesSystem` (`games/fh2/src/fh2_collectibles.cpp`) |
| **Traffic, Drivatars & Head-to-Head** | AI Festival racers on US roads | **Roaming Drivatars** + instant **Head-to-Head** challenges integrated with right-hand European traffic (`+2.2 m` lane offset) over `Anthem.nav` | `Fh2NavigationSystem` (`games/fh2/src/fh2_navigation.cpp`) |
| **Car Meets** | Absent | Destination-hub **Car Meets** showcasing parked/rolling cars driven by retail `.fcx`/`.fcr` recordings (including negative pre-roll timestamp handling) | `Fh2CarMeetManager` (`games/fh2/src/fh2_collectibles.cpp`) |
| **Showcases** | 10 Horizon Showcases | **4** core Xbox 360 Showcase set-pieces (**Steam Train**, **Aerobatic Jet Team**, **Horizon Airship**, **C-130 Cargo Plane**) driven by disc `.fcx`/`.fcr` telemetry recordings (with an optional 5th coastal finale slot `steam_boat` supported in `Fh2ShowcaseDirector` for extended recording coverage) | `Fh2ShowcaseDirector` (`games/fh2/src/fh2_showcases.cpp`) |
| **Fast & Furious Standalone (`4D530AB5`)** | N/A | Standalone Xbox 360 edition (`4D530AB5` + TU1) running a **10-event** mini-campaign (`DOD_ChargerRT_70_FnF` through `BUG_VeyronSS_11_FnF`) with Tej Parker VO on the Anthem coastal subset | `detect_fh2_edition()`, `build_fnf_campaign_events()` (`games/fh2/src/fh2_session.cpp`) |

---

## 5. UI4 & Localization Deltas

### 5.1 Canonical 10-Locale Code Mapping (`libs/catalog/src/string_table_resolver.cpp`)

FH2 packages string tables under Xbox 360 short region codes (`Media/StringTables/<LOC>.zip`) that differ from BCP-47 language tags. `StringTableResolver::canonical_locale_code()` maps user/system locales to retail archive names and automatically pre-loads `"en"` as a fallback base layer before overlaying the active locale:

| Input Locale Tag(s) | Canonical FH2 Archive Code | Notes |
| --- | --- | --- |
| `en`, `en-us`, `us` | `en` | Base fallback layer (126 `.str` tables / 14,580 entries) |
| `en-gb`, `gb`, `uk` | `gb` | UK English regional spelling |
| `ja`, `ja-jp`, `jp` | `jp` | Japanese |
| `fr`, `fr-fr`, `fr-ca` | `fr` | French |
| `de`, `de-de` | `de` | German |
| `es`, `es-es` | `es` | European Spanish |
| `es-mx`, `mx` | `mx` | Latin American Spanish |
| `it`, `it-it` | `it` | Italian |
| `pt`, `pt-br`, `pt-pt`, `br` | `br` | Brazilian Portuguese |
| `zh`, `zh-tw`, `zh-hant`, `zh-hk`, `cht`, `tc` | `cht` | Traditional Chinese |
| `pl`, `pl-pl` | `pl` | Polish |
| `ru`, `ru-ru` | `ru` | Russian |

### 5.2 8 / 8 UI4 Scene Mapping & Loading Tips (`apps/carview/ui4_gpu_bridge.cpp`)

FH2 renames several Anark UI4 scenes relative to FH1 (notably numeric prefixes and E3-originated title scenes). `score_scene_for_screen()` maps all 8 Shift Engine shell/HUD screen slots directly to retail `Media/UI.zip` scenes:

| `MultiGameUiScreen` Slot | FH2 Retail UI4 Scene Stem | Purpose & Data Binding |
| --- | --- | --- |
| `kTitle` | `e3_startscreen` | Press Start / Title screen with `E3/LogoMedium.xds` |
| `kLoading` | `035_d_loading` | Dynamic loading screen populated with **90** localized tips from `Media/ui/LoadingDefs.xml` |
| `kControls` | `16_dynamic_loading_controller` | Controller layout / loading control card |
| `kHud` | `947_hud` | Live driving HUD (speed, gear, Skill Chain bar, radio now-playing) |
| `kPause` | `925_pause_menu` | Pause menu overlay (`Esc` / Start) |
| `kMapOrSeason` | `h_map` | Southern Europe world map backed by `Map/background/low-0-0.xds` |
| `kPreRace` | `4_c_ini_prerace` | Pre-race grid, difficulty/assists, and event entry screen |
| `kPostRace` | `924_post_race` | Post-race podium, championship points, XP, credits, and Wheelspin ceremony |

### 5.3 Retail Analog Tachometer (`Hud/Dials/*`)

Rather than drawing a synthetic vector dial, `Ui4GpuBridge` resolves FH2's retail analog tachometer sprite layers directly from `Media/ui/Textures.zip` onto the UI atlas:

- `Hud/Dials/MainBackRing.xds` (outer dial ring, 256 px)
- `Hud/Dials/MainBackRing_Inner.xds` (inner dial backing, 256 px)
- `Hud/Dials/Redline.xds` (redline arc overlay, 256 px)
- `Hud/Dials/CenterRing.xds` (center gear/speed hub, 128 px)
- `Hud/Dials/Needle.xds` (RPM-driven rotated needle quad, 256 px)
- `Hud/Dials/ABSOn.xds` / `Hud/Dials/ABSOff.xds` (assist indicator lamps, 64 px)
