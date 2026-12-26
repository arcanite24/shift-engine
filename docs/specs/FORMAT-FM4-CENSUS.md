# Forza Motorsport 4 (Xbox 360) — Stage-0 Empirical Format Census (`FORMAT-FM4-CENSUS`)

> Clean-room empirical format census for **Forza Motorsport 4 (Xbox 360, Title ID `0x4D530910`)**, documenting deltas relative to the FH1/FH2/FM3 ForzaTech 360 baseline (`docs/formats/FORZATECH360_DELTAS.md`). All measurements were collected read-only across retail Xbox 360 STFS Title Updates (TU v1 & TU v4) and 17 STFS DLC packages totaling 2.65 GB, containing 176 unique playable DLC cars, 4 Autovista `*_SLOD` vehicle packages, and 2 Launch Track Pack environments (18 ribbons).

---

## 1. STFS Package Inventory & Container Layout

All inspected FM4 packages are signed read-only Xbox 360 STFS containers (`LIVE` magic, `read_only = true`, Title ID `0x4D530910`, `descriptor_type = 0`).

### 1.1 Content Types Observed

| Content Type | Meaning | Count | Root Layout |
| --- | --- | ---: | --- |
| `0x000B0000` | Title Update (TU v1, TU v4) | 2 | `disc001/media.zip`, `disc001/Media/tracks/LeMans/patch_bin.zip`, `disc001/default.xexp`, `disc001/SpeechFacade_default.xexp`, `disc001/XMediaFacade_default.xexp`, `disc002/default.xexp` |
| `0x00000002` | Marketplace DLC Addon / Expansion | 17 | `Media/<offer>.puboffer`, `Media/DLCZips/<pack>_pri_65.zip`, `Media/DLCZips/zipmount.xml`, `Media/DLCZips/stringtables.xml`, `Media/DLCZips/StringTables_pri_<N>.zip`, optional `cameras_pri_<N>.zip`, `CarModelTuning_pri_<N>.zip`, loose audio/track/AI subtrees under `Media/DLCZips/<pack>_pri_<N>/` |
| `0x00009000` | Xbox Live Avatar Awards | 22 | `asset_v2.bin` + `icon.png` only (non-game avatar cosmetics; skipped during game VFS mounting) |

### 1.2 Title Update v1 vs. v4 (`0x000B0000`)

| Package | Size | STFS Files | `disc001/media.zip` Members | Notable Payloads |
| --- | ---: | ---: | ---: | --- |
| Title Update #1 (v1) | 7.14 MB | 6 | 4 (1 stored, 3 LZX) | `tu_mount.xml`, `tracks/LeMans/Ribbon_01..02/*.pvspatch`, `UI/Textures/UI4/Track_Images/LeMans1.xds`, `disc001/Media/tracks/LeMans/patch_bin.zip` (226 members: 138 `.rmb.bin`, 84 `.bix`, 1 `.stx.bin`) |
| Title Update #4 (v4) | 8.25 MB | 6 | 33 (1 stored, 32 LZX) | All TU v1 LeMans patches + `db/patch/900_execute.sql` (`VipDiscounts`, `CarPIOverrides`), `db/patch/950_execute.sql` (`PlayerLevelDef` levels 151+), `db/patch/23500_execute.sql` (`Data_Car.PerformanceIndex` balance updates), `cars/del_dmc12_82_slod/carpointsofinterest.xml`, `livery/decals/decal492.carbin`, 16-locale `stringtables/*/titleupdate2.str`, 9 UI `.xds` logos/images |

Key mounting delta vs. FH1/FH2 Title Updates:
- FM4 Title Updates place `media.zip` at **`disc001/media.zip`** (not the STFS root), with member paths relative to `Media/` (e.g., `db/patch/900_execute.sql`, `tracks/lemans/...`, `cars/...`, `stringtables/...`). Mounting `disc001/media.zip` at VFS prefix `"media"` resolves all TU overrides onto canonical `media/...` paths.
- `tu_mount.xml` inside `disc001/media.zip` uses `<looseZip Name="Media\tracks\LeMans\patch_bin.zip" Mount="game:\Media\tracks\LeMans\patch_bin\" .../>` to mount the companion `disc001/Media/tracks/LeMans/patch_bin.zip`.

### 1.3 Complete 17-Pack DLC Census (`0x00000002`)

| # | Display Name | Size | Primary Overlay ZIP | Cars | Autovista SLOD | Tracks | DB Patch(es) |
| ---: | --- | ---: | --- | ---: | ---: | ---: | --- |
| 1 | Launch Track Pack | 178.4 MB | `0015_pri_65.zip` + `PhysicsTrack_pri_65.zip` + `Soccer_pri_65.zip` | 0 | 0 | 2 (18 ribbons) | `21000_merge.slt` |
| 2 | Launch Bonus Pack | 388.9 MB | `0017_pri_65.zip` + `PAG_ZondaCinque_09_SLOD_pri_173.zip` | 31 | 2 | 0 | `23000_merge.slt` |
| 3 | Limited Collector's Edition Pack | 388.9 MB | `0017_pri_65.zip` + `PAG_ZondaCinque_09_SLOD_pri_173.zip` | 31* | 2* | 0 | `23000_merge.slt` |
| 4 | November Speed Pack | 114.9 MB | `5c00_pri_65.zip` | 10 | 0 | 0 | `23552000_merge.slt` |
| 5 | December IGN Pack (Speed Pack) | 108.6 MB | `26_pri_65.zip` | 10 | 0 | 0 | `26000_merge.slt` |
| 6 | January Jalopnik Pack | 111.0 MB | `27_pri_65.zip` | 10 | 0 | 0 | `27000_merge.slt` |
| 7 | Hyundai Veloster Bonus Pack | 49.9 MB | `28_pri_65.zip` | 2 | 1 | 0 | `28000_merge.slt` |
| 8 | February American Le Mans Series Pack | 116.2 MB | `29_pri_65.zip` | 10 | 0 | 0 | `29000_merge.slt` |
| 9 | March Pirelli Car Pack | 111.6 MB | `30_pri_65.zip` | 10 | 0 | 0 | `30000_merge.slt` |
| 10 | April Alpinestars Car Pack | 108.5 MB | `31_pri_65.zip` | 10 | 0 | 0 | `31000_merge.slt` |
| 11 | May TopGear Car Pack | 116.9 MB | `32_pri_65.zip` | 10 | 0 | 0 | `32000_merge.slt` |
| 12 | Porsche Expansion Pack | 344.9 MB | `34_pri_65.zip` + loose `UI_pri_25034` / `EN_pri_25034` / `GameTunableSettings_pri_25034` | 30 | 0 | 0 | `34000_merge.slt`, `100001_execute.sql` |
| 13 | Meguiar's Car Pack | 117.0 MB | `35_pri_65.zip` | 10 | 0 | 0 | `35000_merge.slt` |
| 14 | 2013 SRT Viper Pack | 58.2 MB | `36_pri_65.zip` | 2 | 1 | 0 | `36000_merge.slt` |
| 15 | July Car Pack | 105.3 MB | `37_pri_65.zip` | 10 | 0 | 0 | `37000_merge.slt` |
| 16 | August Playseat Car Pack | 113.0 MB | `38_pri_65.zip` | 10 | 0 | 0 | `38000_merge.slt` |
| 17 | September Pennzoil Car Pack | 114.8 MB | `39_pri_65.zip` | 11 | 0 | 0 | `39000_merge.slt` |
| | **Total Unique Content** | **2.65 GB** | | **176** | **4** | **2 (18 ribbons)** | **16 `.slt` + 1 `.sql`** |

\* Launch Bonus Pack and Limited Collector's Edition Pack carry the same STFS content ID and identical 31-car + 2-SLOD roster (`0017_pri_65.zip`, `23000_merge.slt`).

### 1.4 Notable Pack Vehicle & Track Rosters

- **Porsche Expansion Pack (30 cars):** `POR_045_GT3RSR_11`, `POR_16_RSSpyder_08`, `POR_17_911GT3RSR_11`, `POR_17_962C_87`, `POR_23_911GT3Cup_11`, `POR_26_GT1_98`, `POR_2_911GT3Cup_08`, `POR_31_911GT3RSR_05`, `POR_54_911GT3Cup_11`, `POR_550ASpyder_56`, `POR_66_911GT3Cup_05`, `POR_7_RSSpyder_08`, `POR_80_GT3RSR_07`, `POR_911GT2_12`, `POR_911GT2_95`, `POR_911SportClassic_10`, `POR_911Turbo_82`, `POR_914_70`, `POR_944Turbo_89`, `POR_959_87`, `POR_996GT3_04`, `POR_997GT3RS_07`, `POR_997GT3_07`, `POR_997Turbo_07`, `POR_BoxsterS_10`, `POR_CarreraGT_03`, `POR_CarreraRS_73`, `POR_Cayenne_12`, `POR_CaymanR_12`, `POR_Panamera_10`. Also ships `media/expansion.sku`, 20 career events (`Events` IDs 728+), 81 races, 16-locale `Porsche.str`, and `VO_DLC.fev`.
- **2013 SRT Viper Pack (2 cars + 1 Autovista SLOD):** `VIP_Viper_13`, `DOD_Challenger392_12`, and Autovista `VIP_Viper_13_SLOD` (plus Homespace audio `VIP_Viper_13.fev`/`.fsb` & `VIP_Viper_13_EN.fev`/`.fsb`, and 1 Showroom Challenge event).
- **Hyundai Veloster Bonus Pack (2 cars + 1 Autovista SLOD):** `HYU_Veloster_12`, `HYU_VelosterRMR_11`, and `HYU_Veloster_12_SLOD` (with Homespace audio `HYU_Veloster_12.fev`/`.fsb`).
- **Launch Bonus / Limited Collector's Edition Pack (31 cars + 2 Autovista SLODs):** Includes `BMW_M5_12`, `BMW_M5_12_SLOD`, `PAG_ZondaCinque_09_SLOD`, `BUG_VeyronSS_11`, `FER_458Challenge_11`, `KOE_Agera_11`, `LAM_GallardoLP570_11`, `NOB_M600_10`, `RUF_RGT8_11`, `RUF_Rt12R_11`, `TES_RoadsterS_11`, 5 BMW Art Car design variants, and 15 muscle/classic/street vehicles.
- **Launch Track Pack (2 environments, 18 track ribbons):**
  - `PhysicsTrack` (**Benchmark High Speed Ring**): 16 ribbons (`Ribbon_00`..`Ribbon_06` forward, `Ribbon_07_R`..`Ribbon_13_R` reverse, plus `Ribbon_14` 402 m quarter-mile drag and `Ribbon_15` 805 m half-mile drag). `PhysicsTrack_pri_65.zip` mounts at `Media/Tracks/PhysicsTrack/bin/` (3,808 members: 1,847 `.rmb.bin`, 1,782 `.bix`, 130 `.bin`, 45 `.fxobj`, 1 `.stx.bin`). Loose `Media/Tracks/PhysicsTrack/Ribbon_XX/PhysicsTrack_track_XX.col` and 126 `Media/AI/Tracks/` MLP files sit under `Media/DLCZips/0015_pri_65/Media/`.
  - `Soccer` (**Top Gear Soccer Field**): 2 ribbons (`Ribbon_00`, `Ribbon_01`, 182 m and 200 m arenas), with **2 Time-of-Day profiles** (`TrackSettings.xml` + `TrackSettings1.xml`, `EnvironmentTimeOfDay` rows 32 & 33). `Soccer_pri_65.zip` mounts at `Media/Tracks/Soccer/bin/` (718 members: 383 `.rmb.bin`, 260 `.bix`, 37 `.fxobj`, 34 `.bin`, 1 `.stx.bin`).

---

## 2. Archive Compression & `zipmount.xml` Overlay Rules

- Every DLC archive (`*_pri_65.zip`, `StringTables_pri_<N>.zip`, `cameras_pri_<N>.zip`, `CarModelTuning_pri_<N>.zip`, `PhysicsTrack_pri_65.zip`, `Soccer_pri_65.zip`) and TU archive (`disc001/media.zip`, `patch_bin.zip`) uses **ZIP Method 21 (Xbox 360 XMem LZX)** and **Method 0 (Stored)** exclusively (zero Method 8 Deflate entries observed). Every entry carries the Turn 10 `0x1123` fast-payload-offset extra field.
- **Car Packaging Delta:** Inside DLC `*_pri_65.zip` overlays, cars are stored as **unpacked per-car directories** `media/cars/<MediaName>/*` (32–45 files per car: `.carbin` models, `.xds` textures, `carattribs.xml`, `shadersettings.xml`, optional in-car digital gauge `dash_<car>.bgf/.bsg/.fbf` scenes) rather than nested per-car `.zip` files. VFS car discovery must therefore recognize both `media/cars/<name>.zip` (disc-packed) and `media/cars/<name>/*.carbin` (DLC directory-packed).
- **`zipmount.xml` Directory Mounts:** Unlike FM3 where `zipmount.xml` only referenced `.zip` archives, FM4's Porsche Expansion Pack also maps **loose STFS subdirectories** via `<zip>` elements without a `.zip` suffix:
  - `UI_pri_25034` -> `game:\Media\audio\UI\`
  - `EN_pri_25034` -> `game:\Media\audio\VO\EN\`
  - `GameTunableSettings_pri_25034` -> `game:\Media\GameTunableSettings\`

---

## 3. Binary Asset Format Deltas (FM3 -> FM4 -> FH1/FH2)

### 3.1 `.carbin` Vehicle Geometry

Empirically verified across `VIP_Viper_13`, `VIP_Viper_13_SLOD`, `POR_997GT3_07`, and `POR_045_GT3RSR_11`. FM4 sits cleanly between FM3 and FH1/FH2:

| Field | FM3 (`0x0D`/`0x0B`) | **FM4 (Empirically Observed)** | FH1 & FH2 (`0x11`/`0x10`) |
| --- | --- | --- | --- |
| Header `kind` (`u32`) | `1` (all) | **`2`** (exterior, LOD0, cockpit, Autovista SLOD); **`1`** (rotors/calipers) | `5` (exterior, LOD0, cockpit); `1` (rotors/calipers) |
| Draw-list block | `(4, 4, lods, ..., 1)` | **`(4, 4, lods, ..., 1)`** (`lods = 5` ext, `1` LOD0/cockpit/rotor/SLOD) | `(4, 4, lods, ..., 1)` |
| Part marker (`u32`) | `2` | **`5`** (upgraded to FH1/FH2 part envelope) | `5` |
| Part bounds | `9 x f32` | **`9 x f32`** | `9 x f32` |
| Part metadata (`unk1`..`unk3`) | `28B + records + 4B + shorts + 5B` | **`28B + records + 4B + shorts + 12B`** | `28B + records + 4B + shorts + 12B` |
| Part name length | `u32` | **`u8`** | `u8` |
| Part version (`u32`) | `2` | **`2`** | `3` |
| Vertex pool header | `i32 count, u32 stride` | **`i32 count, u32 stride`** (no `buffer_flag` / `buffer_id`) | `i32 count, u32 stride, u32 buffer_flag [, u32 buffer_id]` |
| Vertex stride | `40` B (body) / `16` B (rotors) | **`32` B** (`snorm16x4` pos dir+len, `u16x4` UVs, `snorm16x4` quat frame, 8 B lighting/extra) | `28` B |
| Subsection version (`u32`) | `2` | **`3`** (followed by 1B flag, `8 x f32` UV transform, 36B unk1, `u8 + u32 len + material`, `i32 lod`, `u32 index_type`) | 5B head (`uv_transform` directly, no leading `u32 sub_ver`) |
| Footer | 24 B `(1, 0, 1, 0, 1, 0)` | **24 B `(1, 0, 1, 0, 1, 0)`** | 24 B `(1, 0, 1, 0, 1, 0)` |

### 3.2 Tracks, Lighting & World Geometry (Launch Track Pack)

| Asset Type | Empirical FM4 Version / Format | Compatibility vs. Engine Baseline |
| --- | --- | --- |
| `.pvs` (`FPVS`) | Magic `FPVS`, version **`0x1B` (27)** (`PhysicsTrack_00.pvs`, `Soccer_00.pvs`) | Sits between FM3 (`0x18` = 24) and FH1 (`0x32` = 50) / FH2 (`0x33` = 51) |
| `.pvspatch` (TU v1/v4) | LeMans ribbon 01/02 PVS delta patch (`u32 version = 1`, `u32 count`, `u16[]` entries) | Applied over Disc 1 LeMans `.pvs` when TU mounted |
| `.col` collision | Monolithic per-ribbon grid (`PhysicsTrack`: `26 x 16`; `Soccer`: `27 x 11`) | **Identical** to FM3 monolithic `.col` (`fh1::parse_monolithic_col`) |
| `.rmb.bin` visual chunks | Big-endian header `kind = 6` (`Soccerout.*.rmb.bin`, `physicstrackout.*.rmb.bin`, LeMans `patch_bin.zip`) | **Upgraded to `kind = 6`** (matches FH1/FH2 `fh1::parse_render_model`, up from FM3 `kind = 4`) |
| `.bix` world textures | Magic `BIX1` (28-byte header + tiled mip chain + `_B.bix` base) | **Identical** to FH1/FH2/FM3 (`fh1::parse_bix_header` / `decode_bix`) |
| `.xds` car & UI textures | `0x34`-byte big-endian header, version `3` (`0x00000003`) + 24-byte Xenos fetch constant | **Identical** to FH1/FH2 (`fh1::parse_xds_header` / `decode_xds`) |
| `.xpr` car cubemap | Magic `XPR2`, `TXCM` cubemap resource (`staticcarcubemap.xpr`, 542,732 B) | **Identical** (`fh1::decode_xpr_cubemap`) |
| `TrackSettings*.xml` | `<TrackSettings Version="60">` with `<SkyboxIndex>` & per-TOD variants (`TrackSettings.xml`, `TrackSettings1.xml`) | Drives Multi-TOD IBL (`world::SkyLightingKind::kMultiTodIbl`) + `parse_track_settings_xml` |
| `*.sh` lighting probes | Per-ribbon spherical-harmonic probe grids (`PhysicsTrack_ribbon00.sh`, `Soccer_ribbon00.sh`, header `u32(4), u32(4), ...`) | Multi-TOD IBL / diffuse SH irradiance probes along each ribbon |
| `.crowd` spectators | Per-ribbon `*_track_XX.crowd` (note `_track_` infix vs. FM3 `*_XX.crowd`) | 12-byte empty header when zero crowd instances |
| AI racing lines | `Media/AI/Tracks/{Level1,Level2,Level3,SegmentProfiles}/<Track>_<NN>.bin` (`MLPDataStart:` header) | Matches `shift_race` `MLPDataStart` parser |

### 3.3 Audio, UI & Localization

- **FMOD Ex `FEV1`:** All 16 inspected FM4 `.fev` banks (Homespace vehicle banks `VIP_Viper_13.fev`, `HYU_Veloster_12.fev`, `BMW_M5_12.fev` + locales, track banks `physicstrack.fev`, `Soccer.fev`, and Porsche `VO_DLC.fev`) report **`ver_le = 0x00400000`** — identical to FH1 and FH2 (upgraded from FM3 `0x00370000`).
- **Digital Gauges:** DLC cars with digital dashboards bundle Anark UI4 scenes (`dash_<car>.bgf`, `dash_<car>.bsg`, `dash_<car>.fbf`) directly inside `media/cars/<car>/` (observed on `POR_045_GT3RSR_11`, `DOD_Challenger392_12`, `HYU_VelosterRMR_11`, etc.).
- **String Tables:** Packed inside `StringTables_pri_<N>.zip` across 16 locales (`BR`, `CHT`, `CZ`, `DE`, `EN`, `ES`, `FR`, `GB`, `HU`, `IT`, `JP`, `KO`, `MX`, `NL`, `PL`, `RU`) using the little-endian **`LSB2`** binary format (`ver = 1`), resolving `_&<hash>` tokens via `shift::catalog::StringTableResolver`.

---

## 4. SQLite `*_merge.slt` & `*_execute.sql` Schema Census

Each DLC pack ships a self-contained SQLite 3 database overlay `media/db/patch/<N>_merge.slt` containing only the subset of tables touched by that pack (10 tables for Launch Track Pack, 65 tables for 2013 SRT Viper Pack, 69 tables for Porsche Expansion Pack).

### 4.1 Key Tables & Observed Columns

| Table | Cols | Key Columns Observed | Notes / Deltas vs. FM3 & FH1 |
| --- | ---: | --- | --- |
| `Data_Car` | 117 | `Id`, `Year`, `MakeID`, `DisplayName`, `ModelShort`, `MediaName`, `ClassID`, `BaseCost`, `PerformanceIndex`, `CurbWeight`, `DriveTypeID`, `RegionID`, `CountryID`, `StockWheelID`, `GaugeID`, `IsDrivable`, `IsUnicorn`, `HasLivery`, `HasRaceLivery`, `HasCarExperience`, `IsCarExperienceUnlocked` | `PerformanceIndex` is normalized `REAL` in `[0.0, 1.0]` (e.g. `0.517064` -> PI ~517); `CurbWeight` is stored in 100-kg units (e.g. `13.94797` = 1,395 kg); `DisplayName`/`ModelShort` store `_&<N>` stringtable hashes; `IsSelectable` is absent (defaults to `true`) |
| `List_CarMake` | 8 | `ID`, `DisplayName`, `ManufacturerCode`, `CountryID`, `IconPath`, `IconPathLight`, `IconPathBase`, `Profile` | Standard ForzaTech make table (`POR` = ID 39, etc.) |
| `Tracks` | 34 | `id`, `DisplayName`, `ShortDisplayName`, `MediaName`, `RibbonIndex`, `ReverseIndex`, `Length`, `DefaultStartGridPositionsId`, `FlyingStartPosId`, `Logo`, `LogoSmall`, `IsRealWorld` | Launch Track Pack (`21000_merge.slt`) adds 18 rows (`PhysicsTrack` IDs 190–195, 210–219; `Soccer` IDs 330–331) |
| `Environments` | 12 | `Id`, `Location`, `ImagePath`, `MediaName`, `DisplayName`, `ShortDisplayName`, `CountryId`, `MapX`, `MapY` | Parent environment grouping for track ribbons |
| `EnvironmentTimeOfDay` | 6 | `Id`, `EnvironmentId`, `TimeOfDayIndex`, `Temperature`, `Description`, `Icon` | Multi-TOD IBL lighting selector (`PhysicsTrack`: 1 TOD; `Soccer`: 2 TODs) |
| `Events` | 25 | `Id`, `Name`, `Level`, `CareerTypeId`, `Description`, `NumberOfRaces`, `PittingProfileID`, `CrowdSize`, `CrowdExcitement`, `NumberOfDrivers`, `CashPrize`, `IsDLC` | `NumberOfDrivers = 11` (+ player = 12-car grid) |
| `EventRestrictions` | 4 | `ID`, `EventID`, `BucketId`, `Value` | Uses the 4-column `BucketId` layout (matching FH1/FH2) and 40-bit hex restriction masks (`00008000040124`, `00002000040027`, `0000088004000D04`) |
| `Races` | 7 | `Id`, `EventId`, `RaceNumber`, `TrackId`, `NumLaps`, `ModeRaceNumber`, `TimeOfDayIndex` | Adds `TimeOfDayIndex` per race for Multi-TOD selection |
| `EventShowroomChallenges` | 2 | `CarID`, `EventID` | Autovista showroom challenge linkage (observed in SRT Viper Pack) |
| `Data_CarBody` / `Data_Engine` / `Data_Drivetrain` / `List_Upgrade*` | 3–190 | Full physics, 190-column `List_TorqueCurve`, aero/spring/swaybar/brake/upgrade tables | Complete physics & upgrade records ship per-car in DLC `*_merge.slt` |

### 4.2 SQL Patch Scripts (`*_execute.sql`)

| Patch File | Origin | Behavior |
| --- | --- | --- |
| `db/patch/900_execute.sql` | TU v4 | Creates `VipDiscounts` and `CarPIOverrides` tables and populates overridden base CarIDs |
| `db/patch/950_execute.sql` | TU v4 | Inserts `PlayerLevelDef` rows extending driver level cap above 150 |
| `db/patch/23500_execute.sql` | TU v4 | Executes `UPDATE Data_Car SET PerformanceIndex=... WHERE MediaName=...` balance patches |
| `media/db/patch/100001_execute.sql` | Porsche Expansion | Updates `CareerEventTypes.BannerId` and `Events.EventOrder` |

When running in **standalone DLC/TU mode** (without a Disc 1 `gamedb.slt`), SQL patches targeting base-disc-only tables (such as `PlayerLevelDef`) must be applied tolerantly per statement so missing base tables never abort DLC catalog synthesis.

---

## 5. Full Disc 1 + Disc 2 + TU v4 + 16 DLC Empirical Verification (Wave 1)

| Source | Files | Total Size | Key Verified Assets |
| --- | ---: | ---: | --- |
| **Disc 1** | 4,030 | 7,615.7 MiB | 319 car ZIPs + 4 Autovista `*_SLOD` ZIPs (`5,286` `.carbin`), 32 track dirs (`83` `.pvs`, `83` `.col`, `76` `.sh`), `141/141` `UI.zip` scenes (`35,509` nodes, `0` parse failures), `210` car ZIPs with `233` embedded `digitalgauge/dash_*.bgf` gauges, `95/95` `.fev` (`0x00400000`), `9` `.wmv` FMVs (`4` WMV3 + `5` WVC1, `0` `.bik`) |
| **Disc 2** | 63 | 2,922.5 MiB | Installer XEX + 5 content STFS packages (`2,866.89 MiB`, additional cars, tracks, Autovista SLODs) |
| **TU v4** | 7 | 7.8 MiB | `disc001/media.zip` (`33` members) + `disc001/Media/tracks/LeMans/patch_bin.zip` (`226` members); `lemans_01.pvspatch` (`94,318` B) & `lemans_02.pvspatch` (`94,013` B) |
| **DLCs** | 17 raw / 16 unique | 2,153.4 MiB | Launch Track Pack (`PhysicsTrack` 16 ribbons, `Soccer` 2 ribbons), Porsche Expansion (`30` cars), 2013 SRT Viper Pack, LCE Pack, Hyundai Veloster Pack, 11 monthly car packs |

### 5.1 Binary Layout Confirmations

- **`.carbin` (FM4 `part_version = 2`, `sub_ver = 3`):** Each subsection carries exactly one `u32` index-buffer version before `(index_count, index_size)` (no heuristic scan). 32-byte vertex pools pack 4-component signed-normalized (`SHORT4N`) L1 PRT SH coefficients in bytes `[24..31]` (`w, z, y, x` channel order). Exterior `kind == 2` files store an `anchor_count` at byte offset `352` and derive lamp anchor points from lamp-bearing sub-materials (`head_light`, `tail_light`, `reverse_light`, `lights_*`, `reflector`).
- **`.pvs` (`FPVS`):** Racing circuits and Homespaces use `FPVS` versions `0x19` (`UIThumBig`), `0x1A` (`Alps/Ribbon_03..04`), and `0x1B` (79+ racing ribbons) with 68-byte instance records (`pos_off = 38`, `mat_off = 50`, and per-instance `Light_Map` texture record index `u32 @ +6` bound when a material sets `slots[7] == -1`); `UIThumbnail` uses `FPVS 0x18` (56-byte instance records).
- **`.pvspatch` (`version = 1`):** Big-endian delta applied over FPVS `0x1B` `PvsObjectTable`: `u16[]` removed/added model IDs, `u32[]` removed/added texture indices, `u32[2][]` texture remaps, `u16[]` removed/added instance indices, 28-byte `PvsTexture[]`, per-model texture/effect lists with 80-byte bounds (16 floats + 4 floats), 68-byte `PvsInstancePlacement[]` (with `u32 @ +6` lightmap index), and trailing zone visibility bitset data.
- **Per-Ribbon `*.sh` Probes:** Verified to exact EOF across all `87/87` Disc 1 + Disc 2 + DLC files (`13` version-2 files with `u32 spline_dist_m` group headers + `74` version-4 files with `u16 spline_dist_m, u16 slice_index` group headers): header `u32 version (2 or 4)`, `u32 num_bands (4)`, `u32 group_count`, followed by `u32 probe_count` and `probe_count` probes of `f32 lateral_key` + `3 x num_bands` big-endian `f32` L1 SH irradiance coefficients.
- **World CAFF / `.bix` / `.stx.bin` Textures:** Sky dome CAFF textures (e.g. Bernese Alps `SKY_DIFF_1` `_0x00000005.bin`) reach full Xbox 360 Xenos `8192 x 2048` dimensions (`format = 0x52` DXT1, 8 MiB).
- **`.fxobj` Shaders:** `100%` of inspected Disc 1 track and car `.fxobj` files (`421` unpacked) carry header `0x00000101` (`v1.1`). Car uber-shaders use `v16` (`shaders_v16.fxobj`, `shaders_ui_v16.fxobj`, `shaders_splitscreen_v16.fxobj`, `shaders_16car_v16.fxobj`, `shaders_slod_v16.fxobj`). Track fog uses exponential-2 attenuation (`1 - exp2(-c241.w * max(dist - c241.x, 0))`), and Homespace sky uses HDRI LogLuv (`HS_SKY_DIFF_HDRI_1`).
- **`AudioEngineConfig.xml` Retail Gains:** `gamePlayerEngine=0.6`, `gameOpponentEngine=1.0`, `gameTransmission=0.6`, `gameTire=0.5`, `gameCollision=0.6`, `gameAmbientStatic=0.8`, `gameMusic=0.7`, `menuMusic=0.4`, `gameUI=0.7`.
- **Database Schema:** `gamedb.slt` has `198` tables (`100%` strict subset of FH1's `221` tables; `List_DigitalGauges` removed in favor of per-car `digitalgauge/dash_*.bgf`).
