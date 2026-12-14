# FH2 observations

Historical measurements on specific builds. Use the [current handoff](../FH2.md) for decisions about work. Recheck paths, line numbers and behavior against the selected build.

## M5 integrated freeze (Shared Multi-Game Anark 4.0.7 UI4 Engine & Retail Presentation Parity)

Frozen build: `.local/tooling/m5-final-bin/carview.exe` (SHA-256 `1D412188E6EBB8F18C2915CCC7CFEAA8B575B16F32B5EB75A00060E973A344EF`, short `1d412188e6eb`, commit `3df58c6f`). Launcher: `.local/tooling/m5-final-play.ps1` (`-Check` verified; prior launchers `m1`..`m4` preserved).

- **Commits landed (`509c8250`..`3df58c6f`):**
  1. `509c8250` (Spec): `docs/specs/UI4_ENGINE_M5.md` architecture spec for Layer 1/2/3 shared UI4 engine.
  2. `df4f8334` (M5.0): TU2 Anark 4.0.7 binary/runtime contract trace, 12 `fh2_inspect.py` snapshots (`.local/tooling/m5-ui4-inspect/`), 2 schema-verified local claims, and `ui4_corpus_audit_tests`.
  3. `940d3624` (M5.1): Complete Layer 1 parsers & registries (`anark_hash_v4.h`, `anark_scene_v4.h`, `respack_registry.h`, `anark_{fbf,bsg,bgf}_parser.cpp`, `respack_registry.cpp`) decoding **574/574** retail triplets byte-exact to EOF with **0 parse errors and 0 ref errors** across FH2 (`254/254`), FH1 (`205/205`), and FM3 (`115/115`).
  4. `1676e6f5` (M5.2): Layer 2 unified evaluator, timeline v4, all 11 slide commands, all 9 retail contracts, native behaviors (`EventFire`/`DataBoundText`/`Localizable`), and persistent `Ui4SceneDirector` (`ui4_director_tests`).
  5. `b136848f` (M5.3): Layer 3 Vulkan 1.3 `Ui4VkRenderer`, `Ui4RttPass`, `Ui4TexturePool` (4-frame deferred retirement), `ui4_draw_compiler`, `ui4_mesh.{vert,frag}` (+ prebuilt `.spv`/`.wgsl` and `shader_manifest.json` 58/58 VK1.3/Metal3/DX12 portable), verified via live GPU readback (`ui4_vulkan_pass_tests`, 0 core+sync validation errors).
  6. `f61fee68` (M5.4): Shared title-agnostic `Ui4DirectorHost`, FH2 boot/title/video calibration/loading migration, GPU 8-bit stenciled radial tach sweep (`947_HUD`), smooth real-dt slide transitions, and real FMOD `ui4audio` cues (`ui4_m54_flow_tests`).
  7. `428117bc` (M5.5): Migrated FH2 career, shop, starter car/paint picker, 4-tab pause, Perks, Autoshow/My Cars, Auto/Custom Upgrade, Pre-Race Assists (cached real-dt `INTRO`/`Focused`/`Blurred` slides), Starting Grid, and Post-Race screens onto `Ui4DirectorHost::prepare_scene_overlay`; bound `Anth_EventHub_HorizonFinal`; retired dead Wheelspin glue and tightened `Q019` guardrails (`ui4_m55_career_screens_tests`).
  8. `3df58c6f` (M5.6): Multi-game convergence across FH1, FM3, FM4, and `MultiGameUi4Host` fullscreen overlays (emitting real mounted UI4 draw commands + calibrated non-16:9 backdrops), GPU RTT draw-list pipeline for `DigitalGaugeRttHost`, and 4-frame-safe `Ui4GpuBridge` deferred atlas retirement (`ui4_m56_multigame_tests`).
- **Verification suites:**
  - `ctest --test-dir build -LE corpus -j 8` with `SHIFT_VALIDATION=1` + `VK_LAYER_VALIDATE_SYNC=1`: **132/132 passed (100%)**.
  - Mounted FH1/FH2/FM3 corpus CTests (`fh2_gameplay_corpus`, `fm3_gameplay_corpus`, `multi_game_ui4_corpus`, `ui4_corpus_audit_corpus`, `ui4_parser_v4_corpus`): **5/5 passed (100%)**.
  - Python tooling: `tools/re` **72 OK** (13 skipped mounted/MCP checks), `tools/parity` **48 OK** (1 skipped), `tools/race` **24 OK** (1 skipped).
  - 60 Hz 30-frame deterministic flicker burst (`.local/tooling/m5-flicker-burst`, `SHIFT_VALIDATION=1` + `VK_LAYER_VALIDATE_SYNC=1`): **`0` Vulkan core/sync validation errors**, `car_flip=0.068%`, `world_flip=0.487%`, `spikes=0` (`passed=False` vs `0.40%` world-flip threshold).
  - Quality/baseline (`--self-test --ci --verify-baseline origin/main`), provenance (`0` guest symbols/decomp snippets), and `clang-format` (`165` files): **all passed**.
- **7-slice live regression suite (`.local/tooling/m5-final-suite`, frozen `1d412188e6eb` vs oracle `c460b0fe736a`, verified by `verify-live-runs.py`):** `trace_errors=[]`, `47/47` checkpoints bracketed, `0/7` smoke, `0/7` strict (**SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**; tracked `parity/fh2/*` untouched). All `7/7` slices improved `ms_ssim` over M4 (`49e394c9623f`):
  - `slice0_cold_boot`: `ms_ssim=0.6308` (M4 `0.6163`), `de00=15.27`, `LUFS=0.10 dB`, `env_corr=0.858` (audio 3/3 PASS), `hard_fails=0`, `strict_gate_fails=2`
  - `slice1_huracan_arrival`: `ms_ssim=0.4329` (M4 `0.4199`), `de00=14.65`, `LUFS=0.68 dB`, `env_corr=0.710` (audio 3/3 PASS), `hard_fails=0`, `strict_gate_fails=2`
  - `slice2_festival_hub`: `ms_ssim=0.4399` (M4 `0.4301`), `de00=19.14`, `LUFS=1.19 dB`, `env_corr=0.724`, `oct=8.15 dB`, `hard_fails=1`, `strict_gate_fails=3`
  - `slice3_championship_race`: `ms_ssim=0.3465` (M4 `0.3310`), `de00=24.48`, `LUFS=0.79 dB`, `env_corr=0.678`, `oct=7.80 dB`, `hard_fails=0`, `strict_gate_fails=4`
  - `slice4_freeroam_loop`: `ms_ssim=0.4238` (M4 `0.4168`), `de00=17.72`, `LUFS=1.33 dB`, `env_corr=0.000`, `oct=13.15 dB`, `hard_fails=0`, `strict_gate_fails=4`
  - `slice5_garage_upgrades_swap`: `ms_ssim=0.3027` (M4 `0.2896`), `de00=25.61`, `LUFS=6.22 dB`, `env_corr=0.000`, `oct=17.90 dB`, `hard_fails=0`, `strict_gate_fails=5`
  - `slice6_activities_rewind`: `ms_ssim=0.2786` (M4 `0.2691`), `de00=22.54`, `LUFS=7.47 dB`, `env_corr=0.000`, `oct=30.55 dB`, `hard_fails=0`, `strict_gate_fails=5`
- **Mandatory 5-Axis Video & Checkpoint Audit (`side_by_side.mp4` + native checkpoint PNGs):**
  1. **World/Festival Props & Layers:** Coastal cliff road, Castelletto festival flags/barriers/spectators, Sisteron night searchlights/tents, and Citadel Circuit grandstands/barriers stream cleanly with zero white flashes or invisible terrain holes; minor night festival stage lighting and background prop density differences remain at Sisteron (`slice2`/`slice5`) and Citadel Circuit (`slice3`).
  2. **Car Spawn & Road Trajectory:** `slice1` Huracán arrival and `slice3` Citadel Circuit 8-car grid spawn and launch cleanly along the authored line; in `slice2`/`slice5` low-speed launch/steering on the Sisteron approach is slightly slower/wider than Oracle (causing `slice5` R8 to miss the Sisteron Hub trigger and collide with a passing traffic Punto at t=36s), and in `slice4`/`slice6` World Map cursor pan speed diverges slightly so Shift remains in the map while Oracle fast-travels to Montellino/Nice.
  3. **Lighting/Materials/Car Paint/Flicker:** Zero speed-tied white flashes and `0` flicker spikes in the 30-frame 60 Hz burst (`car_flip=0.068%`, `world_flip=0.487%`); Huracán yellow and R8 orange paint show slightly cooler/darker tone mapping than Oracle (`ΔE00 = 14.65–25.61`), and night asphalt specular under Sisteron headlights is brighter in Oracle.
  4. **Anark UI4 Layout/Icons/Loading/Transitions:** PressStart (`120_P_PRE_SPLASH`), Video Calibration (`830_GAMMA_ADJUST`), Controller Loading (`16_DYNAMIC_LOADING_CONTROLLER`), `947_HUD` stenciled radial tach, 4-tab Pause (`Anth_925_PAUSE_MENU_FIRSTPASS`), Championship Event modal (`Anth_EventHub`), Pre-Race Menu (`Anth_RaceMenu`), 5×5 Perks Grid (`Anth_Skill_Tree`), Buy Car (`108_C_BUY_CARSELECT`), and World Map (`H_MAP`) render crisply with retail vector fonts and calibrated edge-to-edge backdrops. Remaining UI4 deltas: `slice2` saved-boot exits loading ~5 s earlier than Oracle's Corvette tip card (`hard_fails=1`); `Anth_Skill_Tree` yellow TitleTape is wider and `TitleBacker` is orange vs dark charcoal on Oracle; `108_C_BUY_CARSELECT` lacks the top-down drivetrain glyph under `RWD` and bright white fill inside the 5 stat bars; `slice3` `Anth_EventHub` shows `0/10` divisions complete vs Oracle's `1/10` on the freeroam seed.
  5. **Live Audio Mix & Events:** `slice0` (`LUFS=0.10 dB`, `env_corr=0.858`) and `slice1` (`LUFS=0.68 dB`, `env_corr=0.710`) pass all 3 strict audio floors cleanly; `slice2`/`slice3` stay within `1.2 dB` LUFS with `7.8–8.15 dB` octave-band deltas; `slice4`/`slice5`/`slice6` audio envelope/octave deltas diverge (`env_corr=0.000`) downstream of the map/hub trajectory divergence where Shift stays in menu/freeroam while Oracle transitions into fast-travel/garage/rewind scenes.

## M4 integrated freeze (Data + Decomp First: all destinations, divisions, showcases, economy, finale & post-game)

Frozen build: `.local/tooling/m4-final-bin/carview.exe` (SHA-256 `49E394C9623FD8DDFC39847477EEAADC9E1EE1AC5423B45BF01C4B911E7C7784`, short `49e394c9623f`, commit `aff7a70f`) and `shift-re-tool.exe` (`C32EF19057A2AE2CDBE421972A02AD693010557B7CD1A3D68E5380EDB5060551`). Launcher: `.local/tooling/m4-final-play.ps1` (`-Check` verified).

- **Commits landed (`ee2f8d3b`..`aff7a70f`):**
  1. `ee2f8d3b` (M4.1): 3 Road Trips (`30k/40k/50k CR`, `10k/15k/20k XP`), 12 Destination Event Sets + Set `0` (`Festival Return`, `TrophiesRequired=6`), Opening Heat `208` (`RoadTripEventType=4`), Finale `201` (`RoadTripEventType=3`, 2 laps), `PostFinalEvent.wmv`, all 10 top-level `CarBuckets` divisions & `EventRestrictions`, and post-game free-choice replay (`libs/race/series_progress.{h,cpp}`).
  2. `1972b3cc` (M4.2): All 4 retail showcases (`561` Crop Duster `Route8005` -> `513 DOD_ChargerRT_69`, `544` Attack Helicopter `Route8002` -> `1494 BOW_NemesisEXR_12`, `92` Horizon Express `Route8001` -> `1093 CHE_Corvette_60`, `210` Red Arrows `Route8003` -> `1683 AST_Vanquish_13`) parsed via shared `libs/race/src/showcase.cpp` + `Rewards_EventCars` + `DestinationEvents`; cut `560`/`562` placeholders removed.
  3. `08d91a01` (M4.3): Retail `FirstTimeCareerAnthem.xml` (`InitialCredits=0`), `Economy.xml` scalars (`DestinationRewardXPAmount=2000`, `CreditsBonusPerXPLevel=2500`, `Road_Discovery_Credit=250`, `Flyer_Credit_Tiers=1000/5000/10000`, `FlyerFastTravelDiscountPerFlyer=2`, `FastTravelCost=10000`), 11 `Wristbands` tiers (`0..250k CR`), 51 `AffinityLevelDef` rows (`0..100%` upgrade discount + bonus CR), and retirement of the invented Xbox One Wheelspin reel.
  4. `8e3bb080` (M4.4): All 25 retail `Perks` classified by `Id`/`SlotId`/`PerkType`/`Modifier` (`0 kNone`), bit-3 width decoding added to `restriction_rules_fh2()` so 49/49 `SponsorshipDeals.Value` hex blobs decode cleanly into `RestrictionSet::make`, and per-event `DestinationEvents.SponsorshipDealID` one-shot settlement with `Sell-out`.
  5. `47178473` (M4.5): Shared `libs/race/open_world_activities.{h,cpp}` joining `BarnfindCars.Ordinal` with `Data_Car` (all 10 real car IDs `637, 1578, 2151, 358, 1485, 2049, 2161, 1524, 51536, 51529`, zero `7001..7010` fallbacks), TU2 `barnfinds.xml` + `GlobalRegistry.xml` `Activities/BarnFinds/*` (`MinSpeedBeforeSpawn=8.9408 m/s`, `TriggerZone maxMPH=50`), and all 30 Bucket List missions (`slotID` `01..62`, removing the `<= 30` drop cap) from `Bucket_Challenges_StartEnd_Locations.xml`, `bucketlist_activations.xml`, and all 5 `mission_*.xml` files.
  6. `aff7a70f` (M4.6): Backwards-compatible `Fh2SaveState` + `LavenderShiftProfileImporter` round-trip of `SponsorDealComplete`, `RewardCarAwarded`, `RoadTripDestinationEventSetUnlocks`, `completed_road_trip_ids`, `post_game_unlocked`, `current_road_trip_order`, `RoadTripDestinationVisits`, `Career_Affinity`, and `PerkUnlock`; full-career `fh2_m4_soak_tests` across save/reload boundaries; `tools/re/fh2_progress.py` verified against closed `PlayerDatabase.sqlite` (`63262a3753d7`).
- **Verification suites:**
  - `ctest --test-dir build -LE corpus -j 8` with `VK_LAYER_VALIDATE_SYNC=1`: **125/125 passed** (100%, incl. `fh2_m4_career_tests` & `fh2_m4_soak_tests`).
  - Mounted ISO+TU2 corpus `fh2_gameplay_tests --corpus`: **passed** (`tables=19, xmls=150, barns=10/10 car_id=637, bucket_lists=30/30 retail, showcases=4/4, cars=216/216, owt=90/90, fiz=7804`).
  - Python tooling: `tools/re` 72 OK (4 skipped), `tools/parity` 48 OK, `tools/race` 24 OK.
  - Code quality / guardrails: `check-code-quality.py --tighten` tightened `games/fh2` from `10865` -> `10744` LOC (`-121 LOC` net); `--self-test --ci --verify-baseline origin/main`, `check-provenance.py`, and `check-clang-format.py --diff origin/main` (`118` files) all passed.
- **7-slice live regression suite (`.local/tooling/m4-final-suite`, frozen `49e394c9623f` vs oracle `c460b0fe736a`, verified by `verify-live-runs.py`):** `trace_errors=[]`, `47/47` checkpoints bracketed, `0/7` smoke, `0/7` strict (**SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**; tracked `parity/fh2/*` untouched).
  - `slice0_cold_boot`: `ms_ssim=0.6163`, `de00=15.09`, `hard_fails=0`, `strict_gate_fails=2`
  - `slice1_huracan_arrival`: `ms_ssim=0.4199`, `de00=15.31`, `hard_fails=0`, `strict_gate_fails=3`
  - `slice2_festival_hub`: `ms_ssim=0.4301`, `de00=20.45`, `hard_fails=1`, `strict_gate_fails=3`
  - `slice3_championship_race`: `ms_ssim=0.3310`, `de00=23.62`, `hard_fails=0`, `strict_gate_fails=4`
  - `slice4_freeroam_loop`: `ms_ssim=0.4168`, `de00=17.82`, `hard_fails=0`, `strict_gate_fails=4`
  - `slice5_garage_upgrades_swap`: `ms_ssim=0.2896`, `de00=25.82`, `hard_fails=0`, `strict_gate_fails=5`
  - `slice6_activities_rewind`: `ms_ssim=0.2691`, `de00=23.33`, `hard_fails=0`, `strict_gate_fails=5`

## Player report 2026-12-13 (playtest `20261213-123202`, 35 bookmarks)

Full 21.4-minute manual controller playtest on frozen M3+recorder build `BE3E0AB815C7` (`3e120ba5`, maximized `3840×2071` non-16:9 window, `4× MSAA`, `184,107` frames, `143.44 FPS` avg, `p50 = 6.89 ms`, `p95 = 7.14 ms`, `p99 = 7.75 ms`, `0` non-finite values, `0` validation errors; private archive `.local/tooling/m3-final-controller/20261213-123202/`). Grouped into prioritized workstreams for the next milestone:

### 1. World rendering, missing textures, z-fighting, flags & far horizon
- **Grid intro 100% world culling (`bug_022–025`):** D’oro Cliff Race grid intro at `(8847.5, 101.5, -6589.8)` logged **`DRAWS 0 / 4472 culled`** across `bug_022–024` (world completely missing behind Supra until race start at `bug_025`, `DRAWS 1205`). Investigate HiZ/frustum cull stale depth or camera sync after teleporting to the starting grid.
- **Hidden authoring/editor meshes visible (`bug_005`, `bug_012`):** 3D green arrow helper meshes sitting on the road at `(7840.6, 101.6, -8535.4)` and `(4406.7, 150.4, -8242.9)`, plus cyan translucent trigger pillars behind barriers at `(4406.7, 150.4, -8242.9)`. Filter retail-hidden PVS/editor layer flags.
- **Missing hill/terrain textures & empty far horizon (`bug_008`, `010`, `013`, `019`, `026`, `035`):** Floating far hill and missing sea/horizon below cliff at `(6666.8, 148.3, -8277.2)`, white/untextured terrain hills at `(4429.1, 185.8, -8579.4)`, `(4769.7, 178.7, -7973.9)`, `(7861.1, 139.0, -6460.2)`, `(10575.7, 63.1, -7320.0)`, and `(5213.3, 160.8, -3860.3)`. `stream.csv` logged `11,838` swaps (`0` arena resets, `swap_ms` p50 `39.4 ms` / p99 `65.7 ms`), with `2` swaps showing `white > 0` and `8` swaps showing `miss > 0` (e.g. near `(9094, 9000)`, `(8799, 8646)`, `(4648, 4749)`), indicating missing/unbound far-terrain or splat textures in addition to transient stream misses.
- **Z-fighting on roads & hills (`bug_002`, `007`):** Road surface z-fighting at `(9190.5, 4.4, -7906.7)` and hill z-fighting at `(7377.7, 130.8, -8256.8)` (overlapping LOD/decal/terrain passes).
- **Terrain/road/grass texture blending & low-res grass (`bug_009`, `014`, `021`, `027`):** Harsh square transitions on dirt at `(4443.7, 188.7, -8596.5)`, grass splat blending bugs at `(5241.0, 113.9, -5996.6)`, road blend seams at `(9198.0, 59.5, -6962.7)`, and low-res grass at `(10055.9, 18.9, -7560.2)`.
- **Roadside flags, translucent materials & blinking windows (`bug_003`, `004`, `020`):** Flickering/weird shadows on roadside flags at `(9175.1, 4.4, -7927.4)`, weird translucent surface sorting at `(7911.5, 100.1, -8537.0)`, and blinking emissive house windows at `(9497.8, 38.4, -7275.1)`.

### 2. UI4 screens & non-16:9 aspect-ratio layout
- **Duplicate `START` skip cinematic prompt (`bug_001`):** At `t = 18.4 s` during intro cinematic.
- **Starter Car Picker broken (`bug_015`, `016`):** At `(6176.0, 118.0, -6024.0)` — `HORIZON RECO` overlaps `CHOOSE YOUR FIRST CAR`, wrong `HONDA` logo, UK flag, and red `A 687` badge shown on the `1998 Toyota Supra RZ` with missing model text/carousel.
- **Podium / Post-race screen (`bug_028`):** At `(10098.3, 2.9, -7761.5)` — bare translucent grey box (`D'ORO CLIFF RACE PODIUMS 1/4`) instead of full retail awards/podium UI4 scene.
- **F7 Replay screen broken (`bug_029`):** At `(10092.1, 3.0, -7773.9)` — TV broadcast camera spawns below/outside terrain into empty sky while bottom replay HUD collides with `GPS ROUTE SET / EAST PARK TRAIL` toast.
- **Hub Landing & Upgrade screens broken (`bug_030`, `031`, `032`):** Horizon Festival Hub Landing (`(6144.6, 118.2, -5864.6)`) draws `PC SETTINGS` directly over `EVENTS COMPLETE 1 / 4`; Auto-Upgrade (`uipaintshop`/`uiworkshop`) draws `S1 CLASS` overlapping its description with blank class boxes; on non-16:9 (`3840×2071`, `1.854:1`) fullscreen dim/backdrop overlays stop short of viewport edges instead of spanning full `fw × fh`.

### 3. Physics, ground collision, traffic & AI
- **Car sinking through grass/pavement (`bug_011`, `033`, `034`):** Huracán rear wheels sink into visual grass at `(4380.7, 174.5, -8503.6)`; Supra spawns half-sunk into San Giovanni Hub brick piazza at `(5221.8, 179.7, -3423.0)` right after Fast Travel (`road_y = 179.67`, below visual floor mesh).
- **32 `ground_anomaly` raycast misses in `telemetry.jsonl`:** Downward ground raycast returned `has_road_y = false` on normal roads at `(7828.1, 102.0, -8536.9)`, `(6666.8, 148.3, -8277.1)`, `(4492.6, 154.8, -8216.2)`, `(7197.6, 115.4, -6242.3)`, `(10085.9, 3.15, -7784.9)`, `(10081.0, 3.46, -7804.2)`, and `(5209.2, 160.9, -3870.4)`.
- **Huracán vs traffic collision impulse (`xxx`):** Crashing Huracán into traffic feels overly rigid / car barely deflects; audit player-vs-traffic collision mass ratio and impulse response.
- **Traffic/Drivatars driving into blocked road barriers (`bug_012`):** Multiple Drivatar/traffic cars piled against the concrete Horizon barrier at `(4406.7, 150.4, -8242.9)` attempting to drive through closed opening-route spurs.
- **2 AI stuck recoveries in `collision.jsonl` (D’oro `route 4251`):** Slots `6` and `7` simultaneously triggered `stuck on the line` / `too slow` at `t = 99.94–100.11 s` near `(10142.8–10146.0, 160.9, -6459.7)`.

### 4. Main-thread hitches & audio/load stalls (`summary.json` / `telemetry.jsonl`)
- `100` hitches `≥ 12.5 ms` (`20` severe `≥ 50 ms`; culprits: `os_preempt: 57`, `hud: 32`, `fence_wait: 5`, `world_swap: 2`, `world_sync: 2`, `draw_record: 1`, `pacer: 1`):
  - **Starter car swap hitch (`bug_017`):** `409.8–421.5 ms` (`hud = 352–387 ms`) when cycling starter cars at `(6176, -6024)` (synchronous `.carbin` load on main thread).
  - **Radio station switch / pause hitches (`bug_018`):** `194.5–766.4 ms` stalls where `sim/ws/hud/rec` are `< 3 ms` (classified `os_preempt` because `input_ms` and `audio_ms` are not yet timed separately in `PlaytestSessionHost`) — synchronous XMA/stream bank open when changing radio station or toggling pause.
  - **Blocking transition loads (`hud = 800–1,655 ms`):** Fast Travel (`1,655 ms`, `1,618 ms`), workshop exit/entry (`1,436 ms`, `800 ms`), and D’oro race start (`1,024 ms`) stall the main thread synchronously instead of showing animated loading frames while a worker loads.

## Player report 2026-12-12

The player reported that the career was working well overall. These observations await independent reproduction. The archived controller run used build `46d95e1e895d`.

1. **Fresh save.** The Lamborghini Huracán spawns facing the opposite direction from the first objective.
2. **Traffic.** Tires or wheels sometimes stretch far outside the car body.
3. **Race checkpoints.** Extra checkpoint graphics that appear hardcoded are still visible during races.
4. **D’oro Cliff.** The player fell through the world during their first race after festival arrival. They suspected streaming. The exact location and collision state are unknown.
5. **Map.** Finished races may lack a completion indicator on their map icons. Check how a finish and a podium are distinguished.
6. **Racing line.** Some turns are excessively sharp, as if the line missed the bend.
7. **Camera.** Motion feels uneven despite an apparently steady 144 FPS. The player also noticed occasional minor streaming hitches. Whether the two symptoms are related is unknown.

### D’oro controller log review

Private `m1-controller/20261212-141638`, build `46d95e1e895d`. The saved result is event 5, place 1. The player crossed gate 11 in first at race time 155.725 s. For each of 1,569 slot-zero state rows in `incidents.csv`, project XZ onto the nearest segment of the mounted `media/aiopenworld.zip!anthem/ribbon_00/route4251.owt` and interpolate Y. Car height relative to that line ranged from −0.629 m (48.308 s, four wheel contacts) to +2.353 m (73.308 s, zero contacts). The longest consecutive zero-contact samples ran from 73.108 to 73.708 s after gate 4. The five gaps over a second in incident timestamps coincide with pause frames in `physics.jsonl`.

No sustained fall is apparent in these samples. The OWT describes the course line, not the road surface. This run has no synchronized visual or tile log and cannot exclude a missing draw or a separate incident. Keep the report open. Capture the game window alongside stream requests, collision changes, wheel contacts and player position with matching QPC timestamps.

### D’oro missing road at 10 percent

Windowed controller diagnostics from separate copies of the earned `003e5d7250bc` save. Continue, leave the arrival picker, approach event 5 in free roam, open and close the map at the prompt, enter via X and A. The map, prompt, Street Rivals entry and mounted grid agree. Medium difficulty unchanged, 180 km/h target. Route 4251, front left tire over tile 610. Archives under `.local/tooling`.

- Before, `m1-doro-window` on `d703e3aa06b8`. Window frame 36110560639800 at (9263.91, 53.09, −6981.64) shows white under the field. The 16.308–16.708 s wheel probes have four contacts. The preceding window was centered on (9134.983, −6933.762). The replacement took 791.584 ms, including 0.297 ms of measured reads. The missing road returned when the new window swapped. The diagnostic finished P1 and stopped at the separate awards page.
- Mounted Anthem PVS object 34678 selects `aout.06077.rmb.bin`, with thresholds 100, 1000 and 8000 m. The old asynchronous snapshot rejected the near model at its focus. No visual triangle covered the contact at (9264.41, 53.10, −6981.02). The next snapshot did cover it. The earlier Lavender event-5 trace step 7912 crossed within 2.44 m with all wheels touching. TU2 82EF4510 processes PVS updates. Neither this trace nor static inspection establishes a retail streaming margin.
- Shift's shared streamer now also checks world-space near geometry at the closest distance reachable over its own 120 m recenter interval. Main-view masks, route checks, local placements and mounted thresholds remain intact. This is a Shift residency policy. The new mounted regression compares the local collision and emitted visual surfaces at the recorded contact. Reconstructing all 30 swapped windows against 1,607 sampled front-left contacts reduced missing surfaces from five to zero within 1 m of contact height.
- After, `m1-doro-coverage` on `a7ba9758eba0`. Window frame 36812958654900 at (9263.69, 53.11, −6981.51) shows pavement beneath the entire field, with four player contacts. This identifies a visual gap. An actual fall below the collision mesh remains unconfirmed.

The updated run finished P3 in 183.39 s. The first A on standings changed the pending 29,400 CR and 1,100 XP to 34,989 CR and 6,650 XP on the award page (1/4). A second A restored free roam. Closed save `48504a86ac38` retained the same balance and event 5 P3. The approach began at 28,300 CR and earned 1,100 CR before payout. The destination driver now snapshots the pending state separately and waits for the committed award before dismissing it. The prior timeout was in the driver.

The 29 in-race swaps took 762 ms median, 923 ms maximum on warm media. Maximum measured reads were 3.6 ms. Seven stuck recoveries were logged among AI slots 2, 3 and 6. Slot 3 first recovered at 47.575 s near (9354.5, 50.2, −7028.1). Check the preceding approach and earlier impacts in `ai.csv`, `collision.jsonl` and `frames/index.csv` before attributing those recoveries to a driving decision.

### D’oro OWT v2 line and pileup

Version 2 `.owt` records store two lane values at `+32` and `+36` before the racing-line displacement at `+40`. Shift previously read `+32` and overwrote `point.offset` with `preferred_lane` when `hold_grid_lane` was active. Build `6bc4cb79de67` reads `+40` for `ver == 2`, retains v2 displacements in `UnifiedSplineAiBrain`, and measures pack lookahead along `(race_x, race_z)`. Mounted route 4251 samples 490, 506 and 520 match independent Lavender opponent approach, apex and exit positions within 1 m (`tests/fh2_route_corpus.h`).

- `m1-doro-line` on `6bc4cb79de67` used a fresh copy of `m1-opening-marked/profile` (`003e5d7250bc`), event 5, free-roam entry, 180 km/h target and Medium difficulty. Finished P2 in 190.29 s, paid once to 35,689 CR and 6,350 XP (1/4 podiums, closed save `f5bbd0f9450f`).
- Winning opponent (slot 2) finished in 155.33 s (vs 178.22 s on `a7ba9758eba0`). World body-contact samples dropped from 888 to 161, and the first sharp-turn stuck recovery at (9354.5, 50.2, −7028.1) cleared.
- Remaining AI issue: car-to-car pair samples rose from 633 to 6,846 (8 recoveries). On the downhill bend near (10106.7, 113.1, −6866) at 82–87 s, slots 1, 3 and 5 oscillated between `steer = ±1.00`, hit the wall, and stopped near (10099.6, 113.7, −6937); following cars lacked lateral avoidance under `hold_grid_lane` and sat stopped behind slot 1 for ~26 s until `stuck on the line` fired at 123 s.
- All 121 non-corpus CTests, 3 mounted corpus tests, 144 Python tooling tests (`tools/re`, `tools/parity`, `tools/race`), quality/baseline and provenance checks passed. Private `m1-line-suite` (`m1-line-suite/verify.log`) bracketed all 47 checkpoints with zero trace errors, 1/7 smoke (`slice5_garage_upgrades_swap`), 0/7 strict (`slice2` hit two missing Shift captures at cp04–05). **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**.
- Follow-up build `f6967809c4c1` (`m1-ai-bin`) adds grade-aware downhill braking deceleration in `UnifiedSplineAiBrain::rebuild_target_speeds`, wires FH1's shared `drive::ai_traction` slip/counter-steer guard plus yaw-rate damping into `hold_grid_lane` pack racing, and adds lateral bypass around stalled peers (`< 4 m/s`).
  - `m1-doro-ai` (event 5, 180 km/h target): **0 AI recoveries** (down from 8), **0 AI body contacts ≥ 12 m/s** (total body samples 161 → 5), **0 AI pair contacts ≥ 12 m/s** (pair samples 6,846 → 333), all 7 AI cars finished cleanly in 154.17–163.07 s.
  - `m1-east-ai` (event 240, 140 km/h target; baseline `m1-east-line` on `6bc4cb79de67` had 1 stuck recovery at 126.1 s, 4 AI body contacts ≥ 12 m/s and 6 AI-AI pair contacts ≥ 12 m/s): **0 AI recoveries**, **0 AI body contacts ≥ 12 m/s** (body samples 89 → 34), **0 AI-AI pair contacts ≥ 12 m/s** (pair samples 726 → 109), all 7 AI cars finished cleanly in 133.61–138.33 s.

### M1 integrated freeze and player-report fixes

Frozen integrated build `.local/tooling/m1-final-bin/carview.exe` (SHA-256 `8C9BC2AD24FEDEA3608ADF869DD27272AB756FF0131220F10C6A6A232E4A05A8`, commit `91c1a631`) consolidates all player-report 2026-12-12 fixes:

1. **Procedural checkpoint arches (`b01c2832`):** `apps/carview/titles/fh2/fh2_gps_checkpoints.cpp` no longer emits procedural rectangular `CheckpointArchGpuPose` boxes during mounted races/championships (retaining disc-authored Horizon gantries/banners and open-course ground flares). Verified visually in `m1-doro-final/driving-4251.png`; shrank `apps/carview/titles/fh2/` by 19 LOC.
2. **Traffic wheel stretching (`e6e666ac`):** FH2 traffic `.carbin` wheels ship a 3-vertex stub LOD0 alongside valid `header_bounds[1]/[3]` widths while `header_bounds[0]/[2]` are `±FLT_MAX`. `apps/carview/render/showroom_bake_wheels.cpp` now prefers valid header widths and measures the active `best_lod` vertex pool when falling back. Verified via showroom renders on `FOR_Fiesta_09`, `VW_Fox_11`, `FOR_Transit_11`, `PG_BoxTruck_14`, `PG_Bus_14`, and `FOR_Ka_11`, plus `test_traffic_wheel_bounds_ignore_stub_lod0` in `playability_fixes_tests`.
3. **Map completion indicators (`48590f16`):** Traced TU2 `CMapRenderProfileLayerCareerIcon` (`82775B60`, `82B35F28`, `82B35990`, `82B35B68`) against `MapProfileFullscreen.xml`, `MapIconSheet.xds`, and `gamedb.slt` (`Tracks.RibbonConfiguration`, `Races.RaceModeId`, `DestinationEvents.RoadTripEventType`). Implemented shared `resolve_map_activity_icon` / `draw_resolved_map_icon` in `apps/carview/screens/map/map_profile.{h,cpp}` (shrinking `apps/carview/titles/fh2/`):
   - Circuit (`laps > 1`): orange `(2,0)` when unplayed or finished P4–P8, blue `(3,0)` when podiumed (P1–P3).
   - Sprint (`laps == 1`): orange `(1,0)` vs blue `(0,0)` on podium.
   - Street race (`RaceModeId == 1`): orange `(2,1)` vs blue `(4,0)` on podium.
   - Horizon Finale: gold Horizon rosette `(0,1)`; completed Showcases ghost alpha to `89` (`0x59`).
   - `icon_up_career_new` (`NEW` badge `(3,4)`) draws above unplayed events and clears on any finished attempt (including P4–P8), verified in `ui4_phase3_tests`, `m1-doro-final/event-map.png`, and `m1-final-suite/slice4_freeroam_loop/shift/cp05_world_map_hub_snap.png`.
4. **High-FPS 144 FPS camera interpolation & D’oro streaming audit (`91c1a631`):** `DriveCameraController` now snapshots `prev_view_` and `prev_sampled_pose_` before each 120 Hz substep and interpolates by `render_pose_alpha` (world-space for chase cameras, car-local for cockpit/hood/bumper), eliminating 24 Hz beat-frequency judder and lever-arm snap-back at 144/165/240 Hz; `apply_vsync_substep_pll` tightened from `±10%` to `±3%` (`test_high_fps_camera_interpolation` in `driving_shared_core_tests`). D’oro `m1-doro-ai/telemetry.jsonl` + `collision.jsonl` showed `p50 = 16.67 ms`, `p99 = 16.88 ms`, zero collision falls (only automated-driver `facing`/`off_route` resets), and 7 async-world-swap frames at 82–103 ms (left for M2 streaming work).
5. **Integrated live verification on `8c9bc2ad24fe`:**
   - `m1-doro-final` (fresh copy of `m1-opening-marked/profile`, event 5, free-roam entry, `--check-map`): **0 AI recoveries**, **0 AI body contacts ≥ 12 m/s** (1 total), **0 AI-AI pair contacts ≥ 12 m/s** (99 total), **7/7 AI finished** cleanly in `155.59–162.02 s`; closed save `d25b4fc72594` recorded event 5 P8, 31,479 CR, 5,750 XP.
   - All `121/121` non-corpus CTests, `2/2` mounted FH2 corpus tests (`fh2_gameplay_corpus`, `graphics_shared_core_tests`), `72` `tools/re` (4 skipped MCP), `48` `tools/parity`, `24` `tools/race`, `check-code-quality.py --ci --verify-baseline origin/main`, `check-provenance.py`, and `check-clang-format.py --diff origin/main` passed.
   - Full 7-slice live parity suite `.local/tooling/m1-final-suite` verified via `tools/parity/verify-live-runs.py`: `47/47` checkpoints bracketed, `0` trace errors, `4/7` smoke (`57.14%`), `0/7` strict (`0.0%`) — **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**:

| Slice | Smoke | Strict | Mean MS-SSIM | Mean ΔE00 | Audio LUFS Δ (dB) | Audio Env Corr | Max Octave Δ (dB) |
| --- | :---: | :---: | ---: | ---: | ---: | ---: | ---: |
| `slice0_cold_boot` | PASS | FAIL | 0.6408 | 12.68 | 0.28 | 0.932 | 5.02 |
| `slice1_huracan_arrival` | FAIL | FAIL | 0.4207 | 15.40 | 0.46 | 0.684 | 5.51 |
| `slice2_festival_hub` | PASS | FAIL | 0.4850 | 17.97 | 2.70 | 0.510 | 7.26 |
| `slice3_championship_race` | PASS | FAIL | 0.3509 | 21.08 | 0.68 | 0.628 | 8.77 |
| `slice4_freeroam_loop` | FAIL | FAIL | 0.4171 | 17.81 | 1.05 | 0.142 | 10.17 |
| `slice5_garage_upgrades_swap` | PASS | FAIL | 0.4693 | 15.20 | 0.10 | 0.478 | 7.73 |
| `slice6_activities_rewind` | FAIL | FAIL | 0.2760 | 22.64 | 7.58 | 0.000 | 29.36 |

### M2 integrated freeze: Vulkan validation, traffic, AI recovery, rewind & streaming soak

Frozen integrated build `.local/tooling/m2-final-bin/carview.exe` (SHA-256 `F1B5C5A8527ACC27C9823909F19437BDB6A38DA84C4D880AD9BAA7E29F9E2C8B`, commit `4e53c73b`; matching `shift-re-tool.exe` SHA-256 `BE668E9114EE681CE3939CDFA47785D7BEE8D1E8101EE2B57944E2CF5C144FDE`) consolidates M1.5 scalable open-world streaming and all M2 fixes:

1. **Zero live FH2 Vulkan validation & sync hazards (`f56e354c`):** Rebound `shadow_sets_*` and `env_frame_sets_` after environment cubemap replacement (`showroom_multi_title_hooks.cpp`), enabled `VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR` on `contact_shadow_pipe_`, `dynamic_blend_const`, `skid_pipe_`/`particle_pipe_`, `glow_pipe_`, and `stars_pipe_`, and used `color_write` as `srcAccessMask` on cross-frame `msaa_color_`/`final_image` transitions (`renderer_frame.cpp`). Verified under `VK_LAYER_KHRONOS_validation 1.4.363` + `VK_LAYER_VALIDATE_SYNC=1`:
   - `123/123` non-corpus CTests passed (including `showroom_vram_tests` 7/7, `rhi_tests`, `rhi_render_graph_tests`).
   - Live windowed FH2 driving (`m2-vk-val-live`, 179 swaps) and live rewind validation (`m2-rewind-live-v2`, 907 swaps, 9,209 frames): **`0` VUIDs, `0` sync hazards, `0` `[vulkan]` validation errors**.
2. **Traffic & Drivatar reliability (`a0eb2d21`):** Synced physics-promotion `wheel_centres`, `tyre_radius`, and OBB `size` to validated `.carbin` wheel bounds in `open_world_traffic_host.cpp` (preventing wheel snap on vans, trucks, and subcompacts) and included active non-hidden Drivatars (`festival_->cars()`) in civilian obstacle avoidance (`population_->step`). Covered by `test_traffic_wheel_sync_and_drivatar_avoidance` in `open_world_traffic_host_tests` + `fh2_road_gameplay_test`. Note: pre-existing synthetic `traffic_tests` pileup check (`peak_c = 5.0` vs `6.5 m/s` in untouched `libs/traffic/`) remains unchanged.
3. **Collisions, recovery & AI pack robustness across all 4 Castelletto events (`ef20cefc`):** Added multi-span curvature probing (`max(span_kappa(3), span_kappa(6))`) for dense OWT v2 curves in `spline_ai_path.cpp`, wired `UnifiedSplineAiBrain::recovery_timer_s_` to a cyclic 3-point wall-stuck reverse recovery maneuver (`test_stuck_wall_reverse_recovery` in `race_director_wave_d_test`), and added `s.skid_sys.break_vehicle(0)` on player recovery resets (`race_field.cpp`). Replayed all 4 Castelletto events from fresh copies of `m1-opening-marked/profile`:
   - Event `217` (Festival Circuit, 3 laps, `m2-cast-217`): `0` AI recoveries, `7/7` AI finished (`232.81–240.49 s`), `0` collision falls, `0` arena resets, `frame_ms` p99 `16.80 ms` (max `17.76 ms`).
   - Event `240` (East Park Trail, `m2-cast-240`): `0` AI recoveries, `0` AI hard contacts `≥ 12 m/s`, `7/7` AI finished (`134.07–138.39 s`), `0` falls, `0` arena resets, `frame_ms` p99 `16.86 ms`.
   - Event `223` (Fattoria Sprint, `m2-cast-223-fix`): `0` AI recoveries (down from `1` wedged at `0.0 m/s` on baseline `m2-cast-223`), `7/7` AI finished (`152.77–171.12 s` vs `184.15 s` baseline), hard contacts `4 → 2`, `0` falls, `0` arena resets.
   - Event `5` (D’oro Cliff Race, `m2-cast-5`): `0` AI recoveries, `0` AI hard contacts `≥ 12 m/s`, `7/7` AI finished (`154.89–159.22 s`), `0` falls, `0` arena resets, `frame_ms` p99 `16.82 ms`.
4. **Live Rewind across streaming/residency boundaries (`4e53c73b`):** Added `GameSession::sync_post_rewind_state()` (`game_session_sim.cpp`) to synchronously guarantee Priority-0 local collision residency when rewinding outside the active collision window, break skidmark ribbons (`skid_sys.break_all()`), reset `have_prev_player_rpm`, sync `prev_player_lap`/`sim_elapsed_sec`, and capture/restore FH2 race UI clocks and start-line crossing state (`WaveDRewindSidecarEntry`, `test_rewind_sidecar_race_clocks` in `driving_shared_core_tests`). Live FH2 verification under Vulkan validation (`m2-rewind-live-v2`, 907 swaps):
   - Free-roam 3-step chained rewind after 6 tile swaps: `225.76 m` backward, resumed cleanly to `83.8 km/h` (`+113.9 m` driven), `0` collision falls; free-roam cancel accuracy `0.08 m`.
   - Active race (Event 5) 2-step rewind: `137.34 m` backward, HUD clock rolled back `00:21.608 → 00:13.875` (`8% → 6%`), rivals restored cleanly, `0` VUIDs, `0` sync hazards, `0` arena resets.
5. **Sustained streaming & memory soaks:**
   - **15-minute 60 Hz open-world tour (`m2-soak-60hz`):** `906.9 s`, `12` legs across Castelletto, Montellino, Nice and coastal highways, `5` live rewinds, `53,645` driving frames, `3,670` async swaps: `frame_ms` p50 `16.60 ms` / p99 `16.75 ms` / max `50.89 ms`; VRAM flat (`1,545.3 → 1,541.6 MB`, peak `1,616.0 MB`); Working Set plateaued cleanly around `5,204–5,241 MB` once Ultra-tier LRU caches filled (`t ≥ 730 s`); `0` arena resets, `0` collision falls; visual screenshots (`soak_early.png`, `soak_mid.png`, `soak_late.png`) confirmed full day/night progression, clean traffic wheel alignment, and intact textures.
   - **5-minute 144 Hz soak (`m2-soak-144hz`, `--vsync off --fps-cap 144`):** `300.8 s`, `4` legs + chained 2-step rewind (`158.38 m`), `41,454` driving frames, `2,989` async swaps: `frame_ms` p50 `6.89 ms` (145.1 FPS) / p99 `7.24 ms` / max `42.23 ms`; VRAM `1,545.9 → 1,396.7 MB`; `0` arena resets, `0` collision falls.
6. **Integrated regression gates on `f1b5c5a8527a`:**
   - `123/123` non-corpus CTests (with `VK_LAYER_VALIDATE_SYNC=1`), `10/10` mounted corpus tests (`world_tests`, `collision_tests`, `camera_tests`, `reset_rules_corpus_tests`, `multi_game_arch_corpus`, `multi_game_ui4_corpus`, `multi_game_localization_corpus`, `fh2_gameplay_corpus`, `fm3_gameplay_corpus`, `fm4_gameplay_corpus`), `72` `tools/re` (13 skipped mounted/MCP) + `48` `tools/parity` (1 skipped) + `24` `tools/race` (1 skipped), `check-code-quality.py --self-test --ci --verify-baseline origin/main`, `check-provenance.py`, and `check-clang-format.py --diff origin/main` all passed.
   - 60 Hz stationary flicker burst (`m2-flicker-burst`, `fh2_first30_m1.shftue` + `detect-flicker.py` with `SHIFT_VALIDATION=1` + `VK_LAYER_VALIDATE_SYNC=1`): `0` Vulkan errors, `car_roi_flip_rate_pct = 0.0075%`, `world_roi_flip_rate_pct = 0.0044%`, `hf_osc_ratio = 0.0983`, `lod_pop_spikes = 0`, `passed = True`.
   - Full 7-slice live parity suite `.local/tooling/m2-final-suite` verified via `tools/parity/verify-live-runs.py`: `47/47` checkpoints bracketed, `0` trace errors, `2/7` smoke (`28.57%`), `0/7` strict (`0.0%`) — **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**:

| Slice | Smoke | Strict | Mean MS-SSIM | Mean ΔE00 | Hard Fails | Strict Gate Fails |
| --- | :---: | :---: | ---: | ---: | ---: | ---: |
| `slice0_cold_boot` | FAIL | FAIL | 0.6106 | 15.34 | 0 | 2 |
| `slice1_huracan_arrival` | FAIL | FAIL | 0.4084 | 15.87 | 0 | 3 |
| `slice2_festival_hub` | FAIL | FAIL | 0.4816 | 17.51 | 1 | 3 |
| `slice3_championship_race` | PASS | FAIL | 0.3456 | 21.40 | 0 | 4 |
| `slice4_freeroam_loop` | FAIL | FAIL | 0.4173 | 17.85 | 0 | 4 |
| `slice5_garage_upgrades_swap` | PASS | FAIL | 0.4325 | 16.59 | 0 | 4 |
| `slice6_activities_rewind` | FAIL | FAIL | 0.2773 | 22.17 | 0 | 5 |

### M3 integrated freeze: world exploration, hubs, garage, upgrades & fast travel

Frozen integrated build `.local/tooling/m3-final-bin/carview.exe` (SHA-256 `8397F936BCA8137F6EBE21781AE99BD463DBCCC95DB24958363A22434B2A42F2`, commit `b0bfe0c3`; matching `shift-re-tool.exe` SHA-256 `4B0FE66CD7CF6C39F7B28CB86A02E59200AEDFACF52A8F14D9F9D6EF6D5A2638`) consolidates all M3 exploration, hub, garage, upgrade, Autoshow, and Fast Travel fixes:

1. **Shell progression lock-step & Fast Travel rules (`8757ea1e`):** Added `MultiGameShell::sync_progression(credits, level, xp)` and `set_car_owned_by_media(media, owned)` (preserving fitted upgrades and supporting sell-car un-ownership), ensured `on_shell_credits_mutated` always propagates shell purchases into `Fh2OpenWorldSession::progression()`, propagated `ft_confirm_is_hub` from `map_snapped_is_hub` so Main Horizon Festival Hub (`kind == 6u, hub_index == -1`) can Fast Travel without the `Fast Travel Anywhere` perk, and rebased road-discovery and speed-activity trackers (cancelling active speed zones) inside `fast_travel_to`, `fast_travel_to_world_pos`, and `reload_world_or_hub`. Covered by `fh2_slice4_freeroam_tests` and `carview_wave_d_assists_rewind_test`.
2. **Garage paint finish, DB-fitted Auto-Upgrade physics, Barn Find sync & Sell Car (`96aed8b1`):** Added `paint_finish_for_slot_tab` in `wave_d_physics_bridge.h` and applied saved `ShellPaintFinish` on both live paint save and swap/reload restore, wired `apply_db_fitted_physics` on both live Auto-Upgrade install and saved-car reload, reset rewind history on exiting 3D workshop bays (`exit_garage_workshop_bay`), synced claimed Barn Finds into shell ownership (`sync_garage_ownership_to_shell`), wired Hub `MY CARS -> SELL CAR` via shared `garage::sell_car`, and moved generic garage slot upgrade conversion helpers into shared `apps/carview/runtime/game_session_shell.cpp` (shrinking `apps/carview/titles/fh2/`). Covered by `test_sell_car_and_paint_finish_roundtrip` in `fh2_slice5_garage_tests` and `garage_tests`.
3. **Autoshow PI sort unification & non-prize resale (`41accb98`):** Moved PI-ascending Autoshow sorting (`garage_sort_by_pi_`) into `MultiGameShell::visible_garage_indices()` and deleted duplicate sort blocks in `fh2_retail_overlays.cpp` and `fh2_director_input.cpp` so Autoshow display, thumbnail prefetch, and purchase confirm index the identical car; marked Autoshow-purchased cars `is_prize = false` in `fh2_director_shell.cpp` so selling a bought car refunds 50% retail value rather than 100 CR.
4. **3D workshop bay pose-freeze (`b0bfe0c3`):** Skipped open-world pose, distance, convoy, road-discovery, and speed-tracker updates in `Fh2OpenWorldSession::step` when `freeze_pose_tracking == true` and passed `boot_flow_.is_blocking_driving() || garage_flow_.is_in_workshop_bay() || s.showroom_mode` from `fh2_director_sim.cpp`, preventing saves inside `uipaintshop`/`uiworkshop` from overwriting open-world coordinates with `{0, 0, 0}` or adding ~12.4 km phantom distance (`fh2_slice4_freeroam_tests`).
5. **Live windowed M3 verification under `VK_LAYER_KHRONOS_validation 1.4.363` + `VK_LAYER_VALIDATE_SYNC=1` + `SHIFT_ASYNC_WORLD_TRANSFER=1`:**
   - **Exploration (`m3-explore-live`, 546 swaps):** `0` VUIDs, `0` sync hazards, `0` collision falls, `0` arena resets; `+36` road nodes discovered (`749 → 785`), Fast Travel board `DISCOUNT_BOARD_FAST_TRAVEL_003` smashed (`10,000 → 9,800 CR`), Speed Trap `speedcamera_010` PB beaten (`41.42 → 49.25 m/s`, `110.2 mph`), World Map `LB` filter, `RT` high-res tile zoom, cursor pan, and `A` GPS route set/clear verified via captured PNGs.
   - **Hubs, Garage, Paint, Auto-Upgrade & Reload (`m3-garage-live`):** `0` VUIDs, `0` sync hazards, `0` falls across both Phase 1 and Relaunch `Continue`; Castelletto Hub entry (`X`), `uipaintshop` 3D bay Matte Lime Green save (`ShellPaintR=811, G=1000, B=380, Finish=3`), Auto-Upgrade `B 687 → B 700` (`-9,600 CR`, `29,050 → 19,450 CR`, DB slots `Clutch`/`Driveline`/`Flywheel`/`Intake`/`TireWidthFront`/`TireWidthRear`/`Transmission` persisted), workshop exit pose preserved at `(9547.66, 2.03, -7945.48)`, rewind-after-workshop guard (`near_origin_bug=false`), and Relaunch `Continue` confirmed all paint, upgrades, credits, and pose restored cleanly.
   - **Autoshow Buy, My Cars Swap/Sell & Reload (`m3-autoshow-live`):** `0` VUIDs, `0` sync hazards, `0` falls across both sessions; Pause Home -> `BUY CARS` purchased `1963 VW Beetle` (`VW_Beetle_66`, `-15,000 CR`, `19,450 → 4,450 CR`) with live hot-swap, Hub `MY CARS` swapped back to `B 700` Matte Lime Green Supra, `SELL CAR` removed the Beetle and refunded exact 50% resale (`+7,500 CR`, `4,450 → 11,950 CR`), and Relaunch `Continue` preserved `11,950 CR` and all Supra paint/upgrade slots.
   - **Fast Travel (`m3-fast-travel-live`, 6 swaps):** `0` VUIDs, `0` sync hazards, `0` falls, `0` arena resets; smashed `DISCOUNT_BOARD_FAST_TRAVEL_003` (`9,800 CR`), Fast Traveled to Main Horizon Festival Hub (`(6152.12, 118.13, -5861.67)`, `-9,800 CR`, `0` false roads, `0` false speed traps) and Nice Masséna Hub (`(-345.25, 4.73, -5812.53)`, `-9,800 CR`), and verified off-hub Fast Travel remained locked (`0.5 m` movement) without the `Fast Travel Anywhere` perk.
6. **Integrated regression gates on `8397f936bca8`:**
   - `.\.local\tooling\m3-final-play.ps1 -Check` passed; `123/123` non-corpus CTests (with `VK_LAYER_VALIDATE_SYNC=1`), `10/10` mounted FH1/FH2/FM3/FM4 corpus tests, `72` `tools/re` (4 skipped MCP) + `48` `tools/parity` + `24` `tools/race`, `check-code-quality.py --self-test --ci --verify-baseline origin/main`, `check-provenance.py`, and `check-clang-format.py --diff origin/main` all passed.
   - 60 Hz deterministic flicker burst (`m3-flicker-burst`, `config/ftue/fh2_first30_m1.shftue` + `detect-flicker.py` with `SHIFT_VALIDATION=1` + `VK_LAYER_VALIDATE_SYNC=1`): `0` VUIDs, `0` sync hazards, `car_roi_flip_rate_pct = 0.0075%`, `world_roi_flip_rate_pct = 0.0044%`, `hf_osc_ratio = 0.0983`, `lod_pop_spikes = 0`, `passed = True`.
   - Full 7-slice live parity suite `.local/tooling/m3-final-suite-v3` (oracle `c460b0fe736a`, verified via `tools/parity/verify-live-runs.py`): `47/47` checkpoints bracketed, `0` trace errors, `0` hard fails, `2/7` smoke (`28.57%`), `0/7` strict (`0.0%`) — **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**:

| Slice | Smoke | Strict | Mean MS-SSIM | Mean ΔE00 | Hard Fails | Strict Gate Fails |
| --- | :---: | :---: | ---: | ---: | ---: | ---: |
| `slice0_cold_boot` | PASS | FAIL | 0.6419 | 12.14 | 0 | 2 |
| `slice1_huracan_arrival` | FAIL | FAIL | 0.4264 | 14.67 | 0 | 2 |
| `slice2_festival_hub` | PASS | FAIL | 0.4423 | 19.75 | 0 | 3 |
| `slice3_championship_race` | FAIL | FAIL | 0.3354 | 23.35 | 0 | 4 |
| `slice4_freeroam_loop` | FAIL | FAIL | 0.4179 | 17.87 | 0 | 4 |
| `slice5_garage_upgrades_swap` | FAIL | FAIL | 0.3294 | 21.64 | 0 | 5 |
| `slice6_activities_rewind` | FAIL | FAIL | 0.2760 | 22.18 | 0 | 5 |

### M3.5 integrated freeze: 2026-12-13 playtest visual, UI4, collision/traffic & hitch closure

Frozen integrated build `.local/tooling/m35-final-bin/carview.exe` (SHA-256 `558804722FAF64DE103EB7A3961D230449F95AAA56EF13B58BE8155C35C80941`, commit `a2d3d773`; matching `shift-re-tool.exe` SHA-256 `F0B8DB02829B185368CD9F980DB1F6BB45F80840E5365A095FEFD27EDD66584E`) closes the 2026-12-13 playtest visual, UI4, collision/traffic/AI, and main-thread hitch backlog:

1. **World rendering, visibility, horizon & materials (`2fde09d9`, `9fe3086c`):**
   - Reset stale HiZ occlusion state on teleport / grid swap to eliminate D’oro grid-intro 100% world culling (`bug_022–025`, `DRAWS 0 / 4472 culled` at `(8847.5, 101.5, -6589.8)`).
   - Filtered retail-hidden E3 authoring helper meshes (`bug_005`, `012`: green 3D road arrows and cyan translucent trigger pillars).
   - Closed coarse-LOD terrain holes, floating distant hill, Mediterranean sea-plane horizon cutoff, and road/hill z-fighting (`bug_002`, `007`, `008`, `010`, `013`, `019`, `026`, `035`).
   - Fixed dusk emissive house-window blinking (`bug_020`), roadside flag shadow artifacts (`bug_003`), and `H_VBLND3_*_SUMO` weight gain + `H_VBLND3_222_*` UVs for dirt/grass/road splat blending (`bug_009`, `014`, `021`, `027`), regenerating all 56 SPIR-V shaders.
2. **UI4 screens & non-16:9 layout (`60f1db66`):**
   - Extended fullscreen backdrops, dimmers, and button-bar gradients edge-to-edge on non-16:9 aspect ratios (`bug_032`, verified live at `1920×1035` / `1.855:1` with `0` Vulkan VUIDs) and suppressed the duplicate intro cinematic `START` skip prompt (`bug_001`).
   - Extracted shared `bind_car_select_108_card` and `draw_post_race_credits_breakdown` into `apps/carview/ui/ui4_grid_layout.cpp` (shrinking `apps/carview/titles/fh2/`), fixing Starter Car Picker (`bug_015–016`: retail `PICLASS/CLASS_<X>` badges, aligned stats, 3 starter thumbnails), Hub Landing (`bug_030`), Auto-Upgrade (`bug_031`: onscreen `CLASS_LIST` with retail PI badges and white `Text_TITLE_MAIN`), Post-Race Credits Breakdown (`bug_028`), and `F7` Replay trackside camera ground clearance + toast suppression (`bug_029`).
3. **Collision seams, traffic impulse/barriers & D’oro AI pack (`f8f7faf8`):**
   - Visually verified `bug_011` grass (`(4380.7, 174.5, -8503.6)`) and `bug_033–034` San Giovanni Hub piazza (`(5221.8, 179.7, -3423.0)`) sit cleanly on `.fiz` surfaces after Step 1’s LOD-mask fix (`0` VUIDs), widened FP64 BVH8 raycast edge epsilon consistently across scalar (`mesh_ground.cpp`), AVX2 (`bvh8_avx2.asm`), and NEON (`bvh8_neon.S`) from `-1e-7/1.0000001` to `-5e-5/1.00005` (`asm_kernels_tests`), and added a 4-corner wheel-footprint fallback (`±0.55 m`) in `PlaytestSessionHost::build_sample`.
   - Rebalanced player-vs-traffic collision response (`BodiesOptions::player_torque_scale = 0.14`, `restitution = 0.20`, `friction = 0.35`, `kMaxTrafficDeltaV = 22.0`, post-crash drag delay `0.45 s`) (`xxx`) and added shared transverse `.fiz` barrier avoidance (`libs/traffic/src/barrier_probe.cpp`, `test_barrier_avoidance`) for traffic and roaming Drivatars (`bug_012`).
   - Added braking margin on `hold_grid_lane`, prevented catch-up rubberbanding from exceeding corner braking speeds, and passed un-capped base speed to `apply_pack_stability` in `libs/race/src/race_director.cpp`. Full live **D’oro Cliff Race (`event 5`, `route 4251`)** replay (`.local/tooling/m35-step4-doro5/`) completed with `0` AI stuck recoveries, `0` hard pair/body contacts (`>= 12 m/s`), `7/7` AI finishing tightly in `155.08–159.38 s` (`min_mid_spd = 18.9–20.0 m/s`), and `0` Vulkan VUIDs under `VK_LAYER_VALIDATE_SYNC=1`.
4. **Main-thread hitches & recorder attribution (`a2d3d773`):**
   - Separated `input_ms` and `audio_ms` phases and culprit buckets in `PlaytestRecorder` / `PlaytestSessionHost` (`playtest_recorder_tests`).
   - Moved live radio XMA decoding off the main thread via `apps/carview/audio/async_radio_decoder.{h,cpp}` (`!headless_` async; `headless_` stays synchronous for deterministic WAV tests). Live 6-station `DPAD_RIGHT` cycle + `START` pause/resume measured **`audio_ms` max = `0.62 ms`** (down from `195–766 ms`), `input_ms` max = `5.18 ms`, `p50 = 8.33 ms`, `p95 = 8.33 ms`, `0` hitches after initial settle (`t > 0.22 s`), `0` VUIDs.
   - Added `SceneHost` car bake caching (`cars_` lookup by `media_name` + `is_slod`), eliminated wasted guest-car upload on player swaps, added background `prefetch_car_bakes_async` triggered on `kFestivalArrive`/`kStarterCarPicker`, and added a bounded decoded engine-bank cache in `vfs_engine_bank_loader.cpp`. Live 5-swap Starter Car Picker benchmark (`bug_017`) cut swap hitches from **`410–422 ms` down to `124–137 ms`** (`0` VUIDs under `SHIFT_VALIDATION=1` + `VK_LAYER_VALIDATE_SYNC=1`).
   - Added `Ui4WorkTransition::ready_for_work()` (`frames_presented >= 2`, `ui4_phase3_tests`) across Fast Travel, Garage/Workshop, and Race loading transitions so the retail loading screen presents before synchronous swap work runs.
5. **Integrated regression gates on `558804722faf`:**
   - `.\.local\tooling\m35-final-play.ps1 -Check` passed; `123/123` non-corpus CTests (with `VK_LAYER_VALIDATE_SYNC=1`), `18` mounted corpus tests (including all 8 multi-game/FH2/FM3/FM4/progression corpus suites; `5` skipped without DLC/saves, `5` pre-existing FH1 base-disc-only failures in `audio_parity_corpus`, `car_corpus_counts`, `physics_tests`, `traffic_tests`, `scene_screen_tests`), `72` `tools/re` (13 skipped) + `48` `tools/parity` (1 skipped) + `24` `tools/race` (1 skipped) Python tests, `check-code-quality.py --self-test --ci --verify-baseline origin/main`, `check-provenance.py`, and `check-clang-format.py --diff origin/main` all passed.
   - 60 Hz deterministic flicker burst (`.local/tooling/m35-flicker-burst`, `config/ftue/fh2_first30_m1.shftue` + `detect-flicker.py` with `SHIFT_VALIDATION=1` + `VK_LAYER_VALIDATE_SYNC=1`): `0` VUIDs, `0` sync hazards, `car_roi_flip_rate_pct = 0.0042%`, `world_roi_flip_rate_pct = 0.0023%`, `hf_osc_ratio = 0.0979`, `lod_pop_spikes = 0`, `passed = True`.
   - Full 7-slice live parity suite `.local/tooling/m35-final-suite` (oracle `c460b0fe736a`, verified via `tools/parity/verify-live-runs.py`): `47/47` checkpoints bracketed, `0` trace errors, `0` hard fails, `1/7` smoke (`slice2`, `14.29%`), `0/7` strict (`0.0%`) — **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**:

| Slice | Smoke | Strict | Mean MS-SSIM | Mean ΔE00 | ΔLUFS (dB) | Env Corr | Max Oct (dB) | Hard Fails | Strict Fails |
| --- | :---: | :---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `slice0_cold_boot` | FAIL | FAIL | 0.6360 | 12.75 | 0.27 | 0.937 | 4.78 | 0 | 2 |
| `slice1_huracan_arrival` | FAIL | FAIL | 0.4316 | 15.15 | 0.63 | 0.687 | 5.14 | 0 | 3 |
| `slice2_festival_hub` | PASS | FAIL | 0.4517 | 19.10 | 1.61 | 0.707 | 7.05 | 0 | 3 |
| `slice3_championship_race` | FAIL | FAIL | 0.3418 | 24.09 | 0.78 | 0.653 | 7.86 | 0 | 4 |
| `slice4_freeroam_loop` | FAIL | FAIL | 0.4192 | 17.85 | 1.02 | 0.126 | 10.18 | 0 | 4 |
| `slice5_garage_upgrades_swap` | FAIL | FAIL | 0.2982 | 24.99 | 6.46 | 0.000 | 18.60 | 0 | 5 |
| `slice6_activities_rewind` | FAIL | FAIL | 0.2751 | 22.45 | 7.17 | 0.000 | 29.63 | 0 | 5 |

   - **5-Axis Side-by-Side Visual Defect Audit (`slice1`, `slice3`, `slice5`, `slice6` `side_by_side.mp4`):**
     1. *World/Festival Props & Layers:* Coastal arrival (`slice1`), Citadel Circuit grid (`slice3`), Sisteron Hub (`slice5`), and Nice Masséna boulevard (`slice6`) render full world geometry, crowds, and barriers with zero grid-culling dropouts (`bug_022–025`), zero green 3D editor arrows (`bug_005/012`), and zero missing hills/sea horizon (`bug_008/010/019`); remaining gaps are minor tree/prop density and festival light-beam intensity deltas vs Oracle.
     2. *Car Spawn & Road Trajectory:* Open-loop shared-pad steering diverges slightly on coastal arrival (`slice1` clips right barrier at `t=29 s` vs Oracle left barrier at `t=28 s`) and Citadel corner entry (`slice3` slower apex speed); in `slice5` and `slice6`, Shift successfully entered the Sisteron Hub -> Corvette swap -> Auto-Upgrade and Fast Traveled to Nice -> drove 188 km/h -> Rewound, whereas Oracle missed the scripted Hub trigger (`slice5`) and map Hub snap (`slice6`), depressing cross-frame MS-SSIM.
     3. *Lighting/Materials/Car Paint/Flicker:* Daytime coastal lighting (`slice1`) and night headlights (`slice6`) show zero window blinking (`bug_020`) and `0.0042%` car / `0.0023%` world flicker; Audi R8 orange/yellow paint saturation and tunnel/asphalt shading still diverge (`ΔE00 12.75–24.99`).
     4. *Anark UI4 Layout/Icons/Loading Screens:* Single FMV `Skip` prompt (`bug_001`), Hub Landing (`bug_030`), Auto-Upgrade class strip (`bug_031`), and first-paint loading screens render cleanly; remaining UI4 differences are minimap arrow/icon styling, HUD leaderboard spacing/colors, and loading transition timing offsets (`slice0` `0.6360` vs `0.64` smoke bar).
     5. *Live Audio Mix & Events:* `slice0` meets all 3 strict audio floors (`ΔLUFS 0.27 dB`, `corr 0.937`, `oct 4.78 dB`), `slice1–3` track within `0.63–1.61 dB` LUFS, while `slice4–6` diverge on envelope correlation and octave bands (`0.000–0.126` corr, `10.18–29.63 dB` oct) due to open-loop trajectory/screen divergence and radio/SFX mix differences.

## Opening route direction

Shift `46d95e1e895d`, private `m1-controller/20261212-141638/physics.jsonl`. The Huracán moved west from X 9466.67 to 9362.24 by 38.6 s, turned around and passed X 9470.37 eastbound at 47 s. This records motion only. Lavender `m1-gps-suite/slice1_huracan_arrival/oracle/oracle_trace.jsonl` step 756 faced west at the mounted start. Steps 1320–1680 continued west through X 9194.65.

Mounted base disc `media/gametunablesettings.zip!firsttimecareeranthem.xml` with TU2, StartPosition (9466.825, 8, −7882.693), rotation −73.5°, 70 mph. Using `tools/race/nav_path.py` on `media/tracks/anthem/anthem.nav` from that start to FestivalWaypoint (6084.03, −5939.193), the initial_experience roads lead west to X 9455.76 (9980 m total). Unrestricted routing leads east to X 9494 (4647 m total). This comparison is a diagnostic. Verify the live Shift route and TU2 selection rule.

### Opening GPS weighting

TU2 image `61c10e1a2278`, matching generated code. In 82E692E8 request 5 selects cost mode 3. The constructor at 82E6BD38 stores the mode at +60 and resolves the initial_experience key at +48. For a way with a road type, 82E6AE10 checks that key in mode 3 using 82E658B8. Presence selects 200 (833F2668), absence selects 1 (82000B34). The edge calculation at 82E6BE88 divides length by this value before turn and direction adjustments. This is a preference. Leaving the seven tagged ways on the mounted Anthem NAV still permits a route back. The live trace establishes direction. It does not expose the request argument directly.

Shift `d703e3aa06b8` selects the opening cost for the coastal festival destination and keeps it during reroutes. New destinations default to normal costs. Spawn unchanged. The synthetic GPS test exercises a detour from an untagged spur and a subsequent ordinary festival request. Mounted `fh2_gameplay_tests --corpus` measured 9975.7 m west (X 9466.88 to 9455.76) versus 4651.7 m east (to 9474.81) with normal routing. The separate autoshow check retained 5536.9 m. Private logs under `.local/tooling/m1-opening-*`.

Fresh diagnostic `m1-opening-suite/slice1_huracan_arrival`, Shift cp03 and cp04. The green minimap route and road arrows lead forward around the first bend. Prior `m1-gps-suite` cp04 showed green behind the car. The input skips movies and applies throttle without steering. At cp05 the car touches the outside barrier. This does not verify the full drive. The slice missed smoke and strict gates (MS-SSIM 0.4230, ΔE00 14.90).

Private `m1-opening-suite/verify.log` covers all seven inputs on that build with Lavender `c460b0fe736a`. All 47 checkpoints bracketed, zero trace errors. Garage alone met smoke thresholds (1/7, previously 4/7), strict 0/7. Cold boot fell below the image similarity threshold, saved hub loading recorded a black oracle frame, and championship race exceeded the color error threshold. Free roam missed audio thresholds and activities/rewind missed visual and audio thresholds. These are single-run regressions with no established causal link to route selection. **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**.

### Fresh route replay

Windowed build `d703e3aa06b8`, ISO and TU2 from the opening receipt, full movies, saves enabled, new private roots and automated controller input. Two launches, neither qualifies as manual acceptance.

- `m1-opening-detour` attempted a NAV side road near (4402, −8232). Green guidance directed a right turn. Straight ahead was blocked by chevrons and concrete, with traffic collecting at the barrier. The objective stayed active. The driver stalled there. This does not prove successful live rerouting. Shift's collision log shows route 3333 active. Mounted Tracks 580 labels it E3 ROAD TRIP and TrackRoute3333.xml ends at the coast. Its use for opening layers remains unverified.
- `m1-opening-marked` followed the marked turn through the same junction (frame 35323180094000). There is a visible gap in the distant landscape. The player reached the backup reveal trigger at 820.36 s, received the Supra, departed the first map at 891.447 s, and opened the arrival map at 1115.84 s. The capture ended on the map before testing dismissal. Closed save `003e5d7250bc` retained 28,300 CR, 1,100 XP, set 1, one arrival and location 6 unlocked and visited. The original profile remains separate.
- In the marked replay 90 swaps at 5 m/s or faster took 659 ms median from request to swap, with 4.6 ms median measured reads and 297 ms median gather. Maximum swap time was 943 ms. Reads overlap worker phases. This run followed another drive on the same media, so it cannot establish cold HDD performance or explain a race-specific visibility gap.

## GPS distance and both Continue branches

On `3630b0c11de9` the San Giovanni objective displayed 4,154 m at the saved position (9080.72, 152.88, −4961.54). The road-trip update clamped GPS length to the straight-line distance and used zero metres to trigger navigation setup. Compare `m1-runout-qualified/p0001.png` and `m1-gps-bin/qualified-gps.png` under `.local/tooling`.

- TU2 826B3510 and 826B35AC read 82B179F0. The valid route provides +624 from 82B202A0–202C8 and 82B188A8, the 3D segment lengths starting with the car to the next node. 82966B38 updates the destination display and clears it on invalid guidance. Next-turn distance uses a separate field.
- Lavender `c460b0fe736a`, `m1-gps-oracle`, earned copy of event 5. Views 007–009 show the Festival Autoshow route and 5.5 km at step 3078. The car was at (10098.5, 3.3486, −7761.4062) and the ISO game object at (6176, 120, −6024), only 4,292 m apart. Independent NAV routing measured 5,515 m. Clearing the route removed the distance in view 012. Original profile unchanged. This measures the destination HUD, not a completed original San Giovanni trip.
- Shift `46d95e1e895d` computed 5,536.9 m in the mounted Autoshow test. The convoy HUD now measures the active GPS path in 3D. The solver and the diagnostic controller can choose different roads. An explicit pending flag initializes the next objective without rearming a cleared route. Arrival still tests the world trigger and speed separately.

Two windowed cold starts used private copies on this build. Neither counts towards a continuous player run.

1. `m1-gps-between` from `m1-return-bin`. Continue returned at the East Park Trail finish with the Supra, 49,283 CR, 36,553 XP, wristband 0 and three eighth places (5, 217, 240). At full zoom out the cursor caught a nearby XP board. Zooming in selected Fattoria Sprint (223) and set the route in free roam (p0009–10). Exit retained the same balances, results and set 1.
2. `m1-gps-bin` from `bank8` (older automated New Racer chain, save SHA-256 prefix `92a8b1652a24`). Startup logged San Giovanni, 188,100 CR and 29,541 XP. The HUD showed about 5.9 km. The diagnostic controller followed its own 283-node path. The mounted destination set 3 maps to location 8. Arrival near (5282.14, 164.50, −3767.28) opened East Wall Scramble at 0/4. A entered the grid and A started route 181, lap 1 of 3 with eight cars (p0003–5). Normal exit retained championship 10109 once, wristband 1, places 1/1/1/2 for events 5/217/223/240 and set 3 with two trips completed. The closed save had 188,600 CR and 29,691 XP. The drive added 500 CR and 150 XP. This check did not isolate the source of those additions.

All ten focused tests including the mounted GPS check and 121 non-corpus tests passed. Quality, baseline, self-test and provenance checks passed. The private `m1-gps-suite` and `m1-gps-verified.json` bracketed all 47 checkpoints without trace errors. Boot, hub, championship and garage met smoke thresholds. Arrival, free roam and activities missed smoke. Strict 0/7. **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**.

## Sprint opponents after classification

Shift `0dab9c66b9f4` cut the AI line one sample after the finish and kept steering opponents towards that endpoint. In `m1-return-bin/race-ai.csv` East Park Trail recorded 3,452 pair samples after at least one participant had finished. Slots 2/3 and 4/6 collided at 27.68 and 26.39 m/s closing speed. Sample counts include sustained contact.

Lavender `c460b0fe736a`, event-240 steps 18231–18565, showed all seven crossing at speed and still under AI control. At step 25577 they were stopped 74–225 m beyond the finish, just before the player completed the course. All seven in each of event-223 and event-5 also stopped beyond the line. The circuit case differs as described [below](#opponents-after-the-finish). Distant cars can repeat a position with nonzero velocity during skipped physics updates. Use the later full-physics samples to check rest.

- TU2 82773A6C, 8253DEA8 and 8253DD68 enumerate the unfiltered route waypoints. 82E67608, 82E68FB8 and 82E6D8A0 build the navigation path. 82E6DA78 determines whether it wraps. The final unflagged waypoint on routes 4251, 4151 and 2264 is approximately 270, 231 and 146 m beyond the marked finish respectively. Route2264.owt (`b76e79469b03`) has 5,770 points. The finish projects to 4050 and waypoint 16 to 4123. Using all remaining 3.44 km for braking would select the wrong endpoint.
- The distant simulator at 82CF142C–1594 uses remaining 3D path length, the stopping distance at 82CEFE58 and 15 m for each rank including self. Rank depends on cars ahead in live progress. At 82CF22BC–23EC the open-course finish latch applies the parking brake below 1 m/s. Full-physics braking onset is still unverified.
- Shift retains the scoring spline for timing and gates, projects the final waypoint's nearest drivable node onto the OWT for steering and pins the continuation for collision. It uses live spline progress and the shared car braking curve to approximate the simulator rule. This does not reproduce TU2's four-node navigation cache or exact parking locations. Rewind restores the latch. The incident CSV labels later samples `runout` to preserve the original finish record.

Shift `3630b0c11de9`, private `m1-runout-bin`, same earned starting profile and 104 km/h diagnostic controller as the [return test](#return-and-reload-retest). Scored line remained 5,230.9 m with 12 gates. Seven opponents crossed in 149.68–162.73 s and stopped 62–137 m past the line with all wheels grounded and speeds under 0.002 m/s. Zero post-finish pair samples. P8 at 04:06.308. Continue paid 1,942 CR and 4,650 XP once, leaving 49,283 CR and 36,553 XP at the authored finish at 18:00. Both runs used automated steering and separate earned copies.

**Open observation.** Earlier in the race, slots 1 and 3 contacted at 92.742 s near 3,244 m after slot 1 oscillated between opposite steering limits on the descent. Slots 5 and 7 contacted at 99.067 s at 16.39 m/s closing speed. The earlier build recovered slots 5 and 1 at 125.25 and 137.56 s. This retest required no resets. It cannot establish that mid-race crashes are fixed.

The eight focused tests, 121 non-corpus tests, quality checks and provenance passed. Private `m1-runout-suite` and `m1-runout-verified.json` bracketed 47 checkpoints without trace errors. Boot, championship and garage met smoke thresholds. Hub caught a black oracle loading frame (cp02, luma 1.0). Arrival, free roam and activities missed smoke. Strict 0/7. **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**.

In the separate championship comparison Shift was under the gantry at 45 s with fewer spectators, behind Lavender at 127 vs 130 km/h. Both cars reached the right tunnel wall at cp08, reading 155 vs 81 km/h. Shift showed more orange paint and an intense warm patch on the wall. Rival names, lap panel layout and minimap indicators still differed. Audio envelope correlation was 0.657 and octave difference 7.95 dB. Twelve moving frames from 45 s failed the flicker check with 11.876% car and 9.653% world flips and no spikes. Motion and compression limit interpretation.

## Where Continue returns the car

Shift kept the entry pose and hour through payout on every course. See `m1-medium-bin/doro-paid.txt` on `46213e28ba29` and `m1-skills-bin/east-closed.txt` on `64de5168b5f0`. This contradicted the live point-to-point finishes. Earlier reports of preserving the entrance describe that behavior.

Lavender `c460b0fe736a`, private `.local/tooling/event-<event>/oracle/oracle_trace.jsonl`. P8 on all four. TU2 database `3e5ee3983333` joins Events to Races to Tracks. ISO `Anthem/Ribbon_00/TrackRoute*.xml` provides the named finish. Each pair of steps below samples the first free-roam clock and then the car after cleanup.

| Event | Race / track / route | Ribbon | Steps | Clock seconds | Restored X, Z |
| --- | --- | --- | --- | --- | --- |
| D’oro 5 | 5 / 942 / 4251 | 2 | 27446, 27461 | 31440 | 10098.5, −7761.4 |
| Festival Circuit 217 | 24 / 574 / 243 | 0 | 47507, 47523 | 63000 | 9506.9336, −6040.0288 |
| Fattoria Sprint 223 | 30 / 950 / 4151 | 2 | 24620, 24638 | 52200 | 8802.5996, −6800.8501 |
| East Park Trail 240 | 47 / 883 / 2264 | 2 | 28786, 28801 | 64800 | 8807.25, −3066.9099 |

The three open courses match `finish_line` within 0.5 mm in XZ. Festival matches entry at step 14545 even though the rewards scene was at 9417.28, −6103.85. D’oro step 27853 and a reload from that same save (`m1-direction-oracle`, seed `fb20c984507f`, step 978) agree on XZ, facing, 24,624 CR and 31,450 seconds. Ground settling changes Y.

- Disc `game_festival_race_flow.xml` 866–905 and TU2 `game_race_flow_states.xml` 820–823 place the player at the named finish for rewards (82AA68F0). Quit at 752–761 bypasses rewards. Cleanup at 511–524 calls 8267DDF8. Status 1 is required, then an explicit end node takes precedence. For these ordinary races the fallback uses the track configuration set 2, 3, 4, 6, 8. The two races with mode 0 have different outcomes. 82B01770 stores the pose and 82B017D0 restores it. Special modes and end-node overrides remain outside this check.
- Career setup 825D27D8–2898 holds the clock and selects nonzero Events.TimeOfDayStart. All four have equal start and end times and style 1. The progress interpolation at 825912D4 and 8258C230 is inactive here. Continue at 579–583 updates the profile via 82AA4D3C, 827ACDE0 and 825963F0. Free roam resumes time at 825D3E38. The extra seconds seen on later frames accrue during play.

### Return and reload retest

Shift `0dab9c66b9f4`, ISO and TU2, windowed, saves enabled. Both timed races used the diagnostic controller at a 104 km/h target on separate earned copies. The results test placement, clock and persistence only. Files below are under `.local/tooling`.

- `m1-return-bin`, East Park Trail, P8. Standings at 04:06.358 still had the entry pose (10477.253, −5777.524), hour 17.074, 47,341 CR and 31,903 XP. Continue saved the XML position (8807.25, 153.127, −3066.91), yaw 0.555766 rad and hour 18 with 49,283 CR and 36,553 XP. The car returned there. Normal exit at hour 18.112 and cold Continue on the same profile preserved the Supra, balances, prior P8 results for 5 and 217 and P8 for 240. After settling it was 0.047 m from the closed XZ, with yaw 0.552723. See `pending.txt`, `paid.txt`, `leave.txt`, `closed.txt`, `resumed.txt`, p0006–8 and p0012.
- `m1-return-circuit`, Festival Circuit, P8 at 07:01.542. The position (9503.785, −6022.992) and heading 1.25291 rad match exactly in `before.txt`, `pending.txt` and `paid.txt`. Hour changed from 14.540 to 17.5 on payout. The event prompt returned and the clock resumed. `closed.txt` retained 41,699 CR and 26,903 XP.
- The existing checkpoint builder validates the named finish against the last marked gate. The grid retains its authored transform and the track classification. Only an accepted finished result changes the return state used by the reward save and free-roam restoration. The mounted test checks all four classifications and start times. No progress interpolation or special end-node placement was added.

All 121 non-corpus and eight focused tests passed along with quality, baseline and provenance checks. Private `m1-return-suite` and `m1-return-verified.json` cover 47 bracketed checkpoints with no trace errors. Hub, championship and garage met smoke thresholds. Boot, arrival, free roam and activities missed smoke. Zero of seven met strict gates. **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**.

The championship timeline tests a different car and course from the earned saves. At 45 seconds the Shift car was still under the gantry with fewer trackside spectators visible. At checkpoint 8 Shift ran mid-tunnel at 128 km/h while Lavender was by the right wall near daylight at 144. Shift had darker tunnel walls and a brighter orange rear deck. The lap and rival panels differed in labels, spacing and colour. Loudness differed by 0.31 dB but envelope correlation was 0.653 and octave delta 7.91 dB. The motion burst of 12 encoded Shift frames at 45 seconds failed flicker detection (car 12.065%, world 10.423%, zero spikes). Camera motion and fallback car bounds prevent attributing that result to a specific rendering defect.

## Two races in one launch

Shift `46213e28ba29`, private `.local/tooling/m1-medium-bin`, mounted ISO and TU2, 1280×720 window, saves on. PID 27112 opened an earned copy of `pod-fresh1` at Castelletto with the Supra RZ B687, 28,300 CR and 1,011 XP. Ordinary controller inputs were chosen manually from the screen. Both grids showed Medium and +25% (p0042, p0162). The long gaps between inputs and repeated resets make the run unsuitable for judging competitive pace.

| Event | Standings | Before Continue | After award and return |
| --- | --- | --- | --- |
| D’oro Cliff Race, 5, route 4251 | P8, 07:27.217 | 29,300 CR, 2,058 XP | 31,379 CR, 6,558 XP |
| Festival Circuit, 217, route 243 | P8, 28:01.667 | 32,129 CR, 10,703 XP | 35,664 CR, 18,803 XP |

- D’oro p0081–83 and `two/telemetry.jsonl` frame 42789 put the recovery at (10209.2, 19.8168, −7608.72). The old ceiling placement was near 26.71 m. All 703 samples within 27 m stayed between 19.6953 and 20.0143 m. The first Continue credited 2,079 CR and 4,500 XP. The second A returned to the event prompt without another award (p0087–92 and `doro-{pending,paid,leave}.txt`).
- Routed in the map, drove cross-country, saw the Festival Circuit prompt, used X and entered the matching three-lap event (p0096, p0151, p0160–63). Pause → B during lap one returned to racing. In `circuit-pause.wav` the per-process stereo peak stayed below 0.000001 for seconds [5,11), with signal either side. The finish captures `doro-finish.wav` and `festival-finish.wav` both contain sustained quiet intervals, then signal on return to play. This does not establish correct music or menu cues.
- The lap HUD showed 10:23.558 and 08:12.858 (p0254). Standings showed a blank player Best Lap. All seven opponents finished by 04:26.100, yet ranked cars remained visible after 14 minutes. At the junction in p0203–05, frame 107928 reset the player with yaw 0.48 at rest. About 2.7 seconds later speed rose from 3 to 28 km/h with zero gas and yaw changed to −1.26. The trace lacks contact identity. The second reset at 108435 returned control. Check post-finish traffic and contact before attributing this to the reset pose.
- Festival Circuit p0281–83 and `festival-{pending,paid,leave}.txt` show one award of 3,535 CR and 8,100 XP. Both results remained P8 and 0/4. The driver had reached level 2 before settlement. The rise of 750 CR between races cannot include the expected 2,500 CR level bonus. The event bank and clean-driving components require separate checks below.
- Selected East Park Trail and set GPS (p0287–88). Closed normally. PID 22940 used the same executable and physical state root, pressed Start through the movie and title, and returned to the Supra near Festival Circuit. `two-closed.txt` and `two-resumed.txt` matched. Map p0305 and p0308 showed P8 for both races. The custom route had cleared. East Park Trail was selectable again and RT drove the car to 44 km/h (p0311–12). `two-reclosed.txt` retained both set 1 results, level 2, credits and XP. This checks a between-races reload after two losses. It cannot establish retail GPS persistence, qualification or a continuous fresh journey.

### Opponents after the finish

TU2 8274A980 and 82748734–827487FC classify each eligible racer at the lap target. 8257B4F0 sends the finish to standings and latches the individual finish flag. 8276CEA0–8276CEB8 stops updating the finished car's pacing ratio. Lavender `event-217/oracle/view-008.png` reports opponent times 04:06.674–04:16.427 and player time 08:03.594. In `oracle_trace.jsonl`, vehicles 35–39, 41 and 42 each travelled 7.79–8.04 km between 266 and 475 seconds after motion started (step 16252). Continued movement agrees with retail. The trace does not establish collision policy. Set `SHIFT_RACE_INCIDENTS` to a private CSV path before launch to identify contacts in a repeat run.

### Lap and skill accounting

TU2 8277A9B4–AA08 and 8277ABC0–AC14 record each completed time, keeping the minimum for timed events and tracking cleanliness separately. 8277EDCC–EDF0 displays it after one lap. Lavender `c460b0fe736a` event-217/oracle/view-008.png shows 02:36.699. Crossings at steps 16651, 26323, 35745 and 45147 give a minimum 156.700 s at 60 Hz. The trace lacks dirty flags. Shift standings now take the minimum completed time (08:12.858 here) independently of the clean record.

TU2 824EEA30, 824EE8C0 and 8322B170 accumulate completed chains and reset event score. 824EE720 and 824EDA98–824EDB20 read the last qualifying row of disc `media/gametunablesettings.zip!EventSkillsXPThresholds.xml` (SHA-256 prefix `a02b789c56d3`). The entire score earns 150, 100, 75, 50 or 20 XP per whole 1,000 at minima 0, 100001, 250001, 500001 or 1000001. 82593F44–94 and 82594018–58 combine finish and skill components before adding XP. Token progress uses a separate bank listener at 82595798–BC, with divisor 20,000 at 8259575C and 82593630. Lavender event-5/oracle/view-011.png shows 4,500 finish, 150 skills and 1,800 clean XP. The trace does not directly time in-race XP. Shift uses the shared race bank for the event component. Clean streak XP, underlying feat values and exact retail commit timing remain unverified.

### Restart and settlement retest

Shift `64de5168b5f0` used mounted ISO and TU2, default Medium, saves enabled, and a private copy of the previous two-result save in `.local/tooling/m1-skills-bin`. Navigation, the abandoned attempts, pause, Restart, standings and Continue used manual controller input. The diagnostic controller in `tools/race/drive_series.py` drove the timed finishes at a 104 km/h target. These results cannot certify a manual finish, competitive AI or fresh continuity.

- Festival Circuit (217) began with 35,664 CR, 18,803 XP and skill remainder 9,570. The first attempt accrued 770 points without driver XP. Pause → Restart → A returned to the grid (p0012). The retry had a manual off-road excursion and recovery, followed by the diagnostic drive. Incident CSV race 2 lap boundaries were 159.77500, 307.91667 and 447.46667 s. The visible 02:19.550 best and 07:27.467 total in `retake-results.png` match. Seven opponents finished by 273.9 s, with no AI gate misses. Of 510 player pair contact samples, 265 involved finished opponents, peak closing speed 4.53 m/s. These are samples, not unique impacts.
- At standings the balance was unchanged and the skill remainder was 11,535. A paid 3,535 CR plus 2,500 level CR and 8,100 finish plus 150 skill XP. A again returned to the prompt at 41,699 CR and 27,053 XP. The map retained P8 with 0/4. The retry's 1,195 and the combined 1,965 points both price to 150 XP, so this run cannot distinguish carryover.
- East Park Trail (240) was selected manually via the map, GPS and world trigger, reaching its grid and 3% in P6 (p0018–19, p0042–44 and `east-driving.png`). The 250 CR since Festival aligns with the road-discovery branch and a change in the discovery bitset. The amount of that incidental award has not been verified in TU2.
- East Park Trail reset check. The first attempt went from 12,195 to 13,470 on the skill counter. Driver XP stayed 27,253. After pause → Restart the counter reached 14,970 by standings. The retry banked 1,500 and paid 150 skill XP. Carryover would have made 2,775 and paid 300. All eight cars finished, no gate miss was logged, and the player was eighth at 04:06.375. The 850 incidental CR before results align with three road awards and a new speedcamera_012 record. The 1,500 matches the current speed-trap skill. Retail eligibility of these side activities in a race still needs a trace.
- At standings `east-pending.txt` held 42,799 CR and 27,253 XP. Continue gave 1,942 race CR plus 2,500 level CR and 4,500 finish plus 150 skill XP. `east-paid.txt`, `east-after.txt` and `east-closed.txt` held 47,241 CR and 31,903 XP, level 4. The closed save recorded P8 at 5, 217 and 240 in set 1.

All 121 non-corpus tests and eight focused checks including the mounted award test passed. The quality and provenance checks passed. Seven live comparisons (`m1-skills-suite`, `m1-skills-verified.json`) bracketed 47 checkpoints without trace errors. Boot, hub and garage met smoke thresholds. Arrival missed visual similarity, championship missed colour (ΔE00 23.83 vs 22.0), free roam missed audio and activities missed both. The championship tunnel capture showed wall contact where the earlier build was centered. No strict successes. **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**.

## Castelletto direction and recovery

On `05c4f7ad1854`, `.local/tooling/m1-drive1` used mounted ISO + TU2, default difficulty and a private copy of the earned `pod-fresh1` arrival. The title and intro were enabled. From the picker, B returned to free roam. Pause → World Map, zoom, select D’oro, set route, return, follow the line to X, enter and start. See p0008, p0041, p0043 and p0044. The input was manual with long gaps between frames. This cannot establish competitive pace or AI quality.

- Pause and resume worked during the race (p0061–62). The first three seconds of the per-process recording `pause-audio.wav` were silent. Signal returned after resume. This says nothing about results audio.
- At the uphill switchback after the tunnel the player turned back downhill. Progress decreased from 23% to 22% without a visible sign in the sampled frames (p0099–104). The player turned back and reached 25%. Quit Race → A returned to the event prompt with the same 28,800 CR as before Quit (p0123–127). No race finish or podium.
- TU2 82536F24, 82509480 and 82500CF8 compare movement and vehicle forward against the local route tangent, then evaluate wrong time ≥ activation **or** correct time < deactivation. 825341D8 initializes correct time high. The disc GlobalRegistry.xml supplies 4.4704 m/s and 2 s activation. 83248A98 defaults the clear interval to 2 s. 826B37C0 and 826A89C0 also check suppression and options. The mounted 947_HUD subtree WrongWay/Sign_Top uses Horizon.zip!Hud/WrongWayIcon.xds. The warning itself does not request recovery.
- Shift `840e6350261f`, `m1-direction-shift` p0003–10, reopened the closed Quit save at D’oro. Reversing at 45 km/h with correct heading showed no sign. Turning against the line displayed the white rounded WrongWay/Sign_Top symbol. The car remained on the bank. The initial patch used the mounted missed-checkpoint delay without the reset fade.

### Automatic player recovery

Lavender `c460b0fe736a`, `m1-direction-oracle`, used the closed event-5 oracle profile. Automated travel positioned the BMW at Festival Circuit. Race inputs were manual. This comparison concerns the common race rule only. Views 018, 029 and 030 show reversing while facing forward without the warning. Views 019, 025 and 027 show the yellow angular U-turn arrow. Views 023–24, 027–28 and 031–32 capture fades or returns. Steps 21447, 22018, 23453, 24487 and 25978 in oracle_trace.jsonl show five returns at zero speed, followed by corrected position. The smallest correction was about 4.3 m. Long waits facing forward and reversing straight did not reset the car. The trace does not label the exact trigger.

TU2 825841C8–82584520 registers the HandOfGodReset values in GameTunableSettings.ini. 82522C98 and 82523104–82523400 evaluate the following conditions in a race.

- Heading dot below 0.342 and speed below 40 mph for at least three seconds. This differs from the older Session check. Forward progress below 5 mph with positive gas and heading dot below one for more than three seconds is a separate trigger. 82EA8AE8 and 82EAAD0C supply gas.
- A missed checkpoint suppresses both timers and triggers strictly after two seconds. Off-road distance is measured past the lateral edge. The delay interpolates from six seconds at 40 m to one second at 100 m.
- 8251CA68 waits for the two-second fade before placement. 82518B28 selects checkpoint or current route position. 82507768, 82507338 and 825089F8 show adjacent sample selection, direction and stopped placement. Fade-in takes one second. Collision suppression uses the separate two-second setting.

Shift uses the mounted OWT centre and tangent, the last earned checkpoint on a miss and the existing road ground query. The fallback if the road is missing is the earned checkpoint. Retail’s full search over neighbouring eligible samples, the exact active checkpoint transform and optional HUD suppression remain unverified. The alternate icon comes from 947_HUD DirectionArrows/graphics/Component/Group/Wrong_Way_Icon. Do not infer recovery timing from HUD visibility.

## D’oro manual finish

`.local/tooling/m1-recovery-shift`, Shift `c4766e4029ec`, ISO + TU2, saves enabled, default difficulty, intro on. Started from the closed `m1-drive1` Quit save, continued at the X prompt and ran D’oro with ordinary pad input. Gaps between inputs were long. This did not test competitive pace, a second event or the uninterrupted career.

- p0003, turned, turn2, fade2 and p0006 show reversing, the yellow arrow, fade and stopped recovery on the road. The player then passed the original 23–25% switchback. The line rose to the tunnel roof on approach and again at 91%.
- p0056–62 show the last tunnel, missing terrain, fall, missed-checkpoint alert, return to the previous checkpoint and line on the ceiling. Frame 35758 reset to (10209.2, 26.71, −7608.72). Mounted route4251.owt sample 2751 is at 19.82 m. Tile 332.fiz contains road at 19.816 m and ceiling at 26.753 m. Lavender event-5 step 22400 has all wheels on the ground at 20.27 m. Shift fell to −432.41 m before frame 36560 recovered to 19.68 m. Steering through the lower tunnel allowed the player to finish.
- p0071–76 show 8/8, 11:19.100, Restart confirmation, B cancel, Continue and return. `pending.txt` had 29,300 CR and 3,211 XP. `paid.txt` and `back.txt` both had 32,490 CR and 7,711 XP, 0/4 podiums. The 500 CR earned since entry was already in the pre-award balance. The process recording `finish.wav` had signal before the finish, silence at seconds 6–32 including standings and rewards, then signal in free roam. This does not establish correct music or menu cues.
- `e47a3b29aca8` samples ground near the authored OWT or grid height. The mounted regression checks the stacked faces in tile 332. The old top-down sampler ignored the authored Y. TU2 82588EB8, 8250ED90 and 824F8050 exclude stability and damage and award 10% for Normal steering. This intermediate build still used the eight-tier opponent bonus. Its 35% matched the earned Hard profile by coincidence.
- `46213e28ba29` uses the four opponent choices in the pre-race shell. Fresh `legacy-seven` cold boot and arrival profiles (decrypted body SHA prefix `0c68b1253a`) have Main/AIDiff 1 and MetaDiff 1. The mounted ForzaProfile.sch agrees. The four closed `event-*` saves instead have AIDiff 2 and MetaDiff 5. Both groups use normal steering, ABS on, full line, automatic, TCS on and rewind on. No isolated fresh starter save established whether the preference changes after arrival.
- The mounted assist labels and TU2 824F8050 map Easy / Medium / Hard / Insane to 0 / 5 / 15 / 25 percent. The shared settings adapter uses simulation tiers 1 / 3 / 4 / 6 for those choices. That adapter is Shift policy. It does not establish retail pace. Older intermediate tiers map to the preceding choice. Medium with the recorded assists gives 25% and projects to 2,079 CR. Hard gives 35% and reproduced 2,635 CR. Five focused checks, 120 non-corpus tests, quality and provenance passed. See the later [two-race retest](#two-races-in-one-launch).

## Castelletto offline awards

Build `627a40c399ab` reads the TU2 database and the disc winner `media/gametunablesettings.zip!Economy.xml` (SHA-256 prefix `d3dfe740bcf9`). For ordinary career finishes, TU2 8257D4F8, 824A3DD0, 82496DA8 and 8258C688 supply track length and lap count. 8258A3D0 and 82589450 use fractional kilometres for the credit base and whole kilometres for offline finish XP with a minimum. 8258B380 and 82588EB8 apply the assist bonus to the full base. 82743AB0, 827404E0 and 826F9E88 scale the integer place share and round to two significant figures. This differs from rounding the full base before splitting it.

The four closed Lavender `event-<id>/oracle/oracle_trace.jsonl` runs each finished P8 of 8. Their near-finish credit changes match a 35% bonus. The mounted championship test reproduced each change from the selected stage and that rate. Finish XP here is calculated, with the D’oro component also visible in view 011.

| Event | Metres × laps | Credit change | Finish XP |
| --- | --- | --- | --- |
| 217 | 3,113 × 3 | 25,374 → 29,843 (+4,469) | 8,100 |
| 240 | 5,166 × 1 | 32,343 → 34,801 (+2,458) | 4,500 |
| 223 | 6,188 × 1 | 16,303 → 19,239 (+2,936) | 5,400 |
| 5 | 5,556 × 1 | 21,989 → 24,624 (+2,635) | 4,500 |

The live credit increase on 217 occurred before Continue. Its later 2,500 CR increase is separate. The transient balance does not prove when a save commits or what Restart undoes. Shift still commits on Continue. Its difficulty menu supplies the rate. See the [profile comparison](#doro-manual-finish) for why these four results apply to Hard. These measurements do not cover perk changes, sponsorship, level bonuses, championship bonuses or other modes. D’oro shows 150 skill XP and 1,800 clean XP separately. Current Shift skill banking does not reproduce this breakdown.

### Driver progression

TU2 82578CE4–82578D78 and 825E7CF8 select the maximum PlayerLevelDef ID at or below total XP. The mounted level 1 starts at zero, level 2 at 10,000, level 3 at 20,000, through level 999 at 9,980,000. 8258EFD0–8258F000 reads CreditsBonusPerXPLevel from Economy.xml. The result copy at 825945A8–825945C0 passes it to the XP bar. 82697D04–82697D80 detects a level crossing and 826944A8 credits the local profile. In event 217 the separate 2,500 CR appeared about 25 seconds after the 4,469 CR race award. Event 5 had no such bonus. Multiple crossings and skipping the animation were not observed.

### Regression scope

The seven comparisons for `e898231bfb6d` finished before testing the economy changes. `.local/tooling/m1-decision-verified.json` records no trace errors across 47 checkpoints, 0/7 strict and 3/7 smoke (festival hub, championship, garage). **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**.

## Castelletto finish decisions

Private Shift diagnostics used a copy of the earned `m1-grid2` D’oro approach, unchanged difficulty and the automated route follower for racing. These runs do not satisfy the controller playthrough or either M1 resume requirement.

| Build and folder | Observation |
| --- | --- |
| `240ef8e6edd1`, `m1-results1` | D’oro P1, X then B restored standings. X then A returned to the same grid. Pending, cancel and retry saves were byte-identical. On the retry P1, Continue took 29,500 CR and 2,584 XP to 44,500 CR and 5,084 XP. Only set 1 event 5 P1 was recorded. X on rewards did not restart. A returned to the prompt. The autosave held the finish position until clean exit. |
| `999d9b916805`, `m1-pose1` | D’oro P5, X displayed the mounted warning, B cancelled. Continue took 29,400 CR and 1,734 XP to 38,400 CR and 3,234 XP with 0/4 podiums. The exact event-entry pose and time survived mid-race autosaves and rewards. Compare `before.txt`, `pending2.txt`, `awards.txt` and `leave.txt`. Road discovery and skill banking can pay separately before standings. |
| Same build, `m1-pose-reload` | Copied the autosave during rewards before leaving. Continue restored the Supra at the prompt with 38,400 CR, 3,234 XP, event 5 P5 and the original trip. X opened the correct event. |
| `e898231bfb6d`, `m1-decision-bin` | Removed standings behind the modal after text showed through the restart warning and reward summary. Built, visual recheck pending. |

D’oro AI recovery logged a stuck rival near (10099, 113, −6870) after 125.6 s in the retry and (10101, 113, −6854) after 124.3 s in the P5 run. See both stdout logs. Cause unknown.

- Lavender captures in `.local/tooling/event-217/oracle/view-008.png` and `event-5/oracle/view-009.png` show Best Lap / Total for Festival Circuit and % Complete / Total for D’oro. The earlier Shift captures `bank1/results-243.png` and `bank3/results-4251.png` used Time / Reward. The TU2 standings headers and row formatters at 8277F090, 8277F1A0 and 8277EE58 use track configuration and truncated percentage. In the mounted update, event 217 uses ribbon 0 and 5, 223 and 240 use ribbon 2. Both 217 and 240 use race mode 0.
- TU2 post-race input at 828CFDA0 routes Continue and Restart separately. 828C9300 opens the PauseMenu restart warning, 828D0000 cancels back to standings or dispatches restart. The mounted festival flow in `game_festival_race_flow.xml` lines 544–588 updates the profile after the results action. Lines 805–843 and 924–960 select post-race audio and rewards. The oracle shows XP then loading and a return to the event. Live restart confirmation and the exact save boundary still need an oracle trace.
- Shift `240ef8e6edd1` defers destination settlement to Continue. The interim reward dialog reports actual Shift awards and podiums. Retail amounts, reward scene sequence and audio remain open. The new decision and column tests, all 120 non-corpus tests and the mounted FH2 gameplay test passed.
- Earlier pause build `c7322483dda7` ran all seven live comparisons. `.local/tooling/m1-hold-verified.json` reports 47 bracketed checkpoints and no trace errors. Strict 0/7, smoke 3/7 (hub, championship, garage). Boot, arrival, free roam and activities also failed smoke. **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**. These comparisons predate the results changes.

## Festival Circuit pause

- Shift SHA-256 `cb98a4463ccca295bfdd242deacb65127cca0278d622c88277e6094f9fd3894b`. Copied the closed `pod-fresh1` profile and settings once to ignored `.local/tooling/m1-09f79de4`. Intro enabled, difficulty unchanged, ordinary virtual controller inputs. Original profile untouched.
- The picker offered Festival Circuit at 0/4 with 28,300 CR. A led directly to pre-race. This path bypassed map discovery and the world prompt, which remain untested here. Compare `pause2.png`, `roadtrips.png`, `nested.png` and the `repeat*` images. Both attempts returned to lap one with elapsed time preserved. Closed normally before finishing.
- [Home slots](../../apps/carview/titles/fh2/fh2_freeroam_menus.cpp#L46) include Road Trips without a race check. [Confirm](../../apps/carview/titles/fh2/fh2_freeroam_menus.cpp#L558) populates career rows, opens the event picker and switches UI4 to HUD. This explains the picker entry. The subsequent return still needs tracing.
- Mounted `media/gamemodes.zip` with explicit TU2 selected base-disc members `Anthem/pause.xml` and `./pause.xml`. Both hashes matched the inspected files. The former delegates to the pause system. The latter declares map, retire and quit exits among others. These declarations alone cannot establish which commands are enabled during a race. The runtime comparison follows below.

### Pause decision and replay

- Lavender build `c460b0fe736a3e5b3642dd40e945ed5c7295e60c05c7a539f085969f6e53bb29` normally replaces the offline tile with PC Settings. For the isolated diagnostic `.local/tooling/m1-stock-tu2`, added `--lavender_pause_settings=false` to the oracle launch arguments. Check `diagnostic.json` for the actual invocation. Copied the earned event-217 profile, exited normally and verified the source unchanged. The original BMW and Shift Supra differ. Compare the event and menu transitions only.
- Confirmed the TU2 Home builder's mode switch, popup dispatch and localization initializers. Effective `media/gamemodes.zip!./pause_hub.xml` comes from TU2. Online and progress have separate transitions. In offline free roam and during Festival Circuit, Home → Down → A uses the LiveStrings unavailable dialog (views 003–004, 013–014). No offline career selection occurs.
- Race Home substitutes Restart and Quit Race for completion and barns, disables Cars and Progress and locks Buy Cars. View 015 shows Quit, B cancels it. Up → A shows Restart. A returns to pre-race (016–017). In the restarted race, Buy Cars reports event unavailability (019–020). Confirming Quit restored the world prompt and 32,343 CR (022).
- Shift diagnostic `.local/tooling/m1-grid1` exercised both offline dialogs, quit cancellation, restart to pre-race and confirmed quit back to the original free-roam position. This seed launched directly from the arrival picker, so the location differs from the oracle's drive-up prompt. The initial dialogs drew two sets of footer prompts.

### D’oro Cliff Race entry and return

- On `m1-grid2` (Shift `4ae1237c3b677ef40c8eb3bdf260b39a851030eaf8b3dcc5c03ce56f91690af0`), the second free-roam capture `freemodal.png` shows the wrapped offline message with a single prompt. From a fresh copy of the closed Supra arrival, dismissed the picker, chose World Map, zoomed and set a route using ordinary virtual pad input. Followed the visible route. Compare `west.png`, `east.png`, `route.png`, `road38.png`, `entry.png`, `grid.png` and `pre.png`. The D’oro map selection, X prompt, championship details and grid agreed. The minimap used a small marker partially obscured by the player arrow. Restart returned to pre-race. Buy Cars and Online Road Trip rejected unavailable actions. Quit canceled on B and exited on A.
- Quit after Restart returned outside the event. At 464 s the Supra was stationary about 25 m from the activation center. During entry it rolled down the slope to about 56 m by grid preparation. The returned car had no prompt and X did not enter. The mounted member `Anthem/career_event_activations.xml` and GameObjs yield a 30 m sphere for event 5. The trigger radius was correct.
- Explicit TU2 resolution selected base `media/gamemodes.zip!./career_event_activations.xml` and `./InGameUI.xml`. The former enters the latter’s entry flow, which enables parking brake and stores position. Shift previously took the return pose when preparing the grid and used only grid service braking. The updated path records position, heading and time when interaction is accepted, holds the parking brake in the entry menu, clears the snapshot on Back, and preserves it across Restart. Keep the cutscene placement separate.
- `m1-hold1` (Shift `c7322483dda70220efd24a6a59f530365fecb7bb309143dde7090c7552f2b59e`) used a copy of the closed, earned D’oro approach. Waited in the entry menu, backed out to the prompt, entered again, drove, tested offline handling, chose Quit and re-entered with X. See `cancel.png`, `ingame.png`, `returned.png` and `reentered.png`. No award expected. Separate diagnostic sessions do not verify the two-race loop.

## Career and regression captures

For destination selection, use `RoadTrips`, `RoadTripLocations`, `DestinationEventSets`, and `DestinationEvents` in `gamedb.slt`. Extend the existing FH2 catalog reader where needed. Trace how the retail code relates those records to Anthem's world trigger and the selected starter before assigning meaning to a row or assuming the first destination. Verify which records Shift actually resolves from the ISO and TU2 during the normal career launch.

- The TU2 first-time-career activity loads both reveal positions from `FirstTimeCareerAnthem.xml` in the disc tunables archive. It arms a 20 m sphere at each position, tests full 3D point and swept-segment entry, and dispatches the arrival flow on either hit. The GPS waypoint is a separate XML value.
- The first tour looks up road trip order 1, then destination-set order 1 for that trip. The TU2 `gamedb.slt` resolves those orders to event set 1 and road-trip location 6, Castelletto. The event set contains races 217, 240, 223, and 5, and showcase 561. These are resolved IDs for this disc and update.
- The [TU2 tally and five original saves](FH2_PORTING_TOOLING.md#original-castelletto-runs-and-progression) distinguish event results from trophies. Set 1 needs four distinct podiums in type-zero events. A better place can improve a trophy. The showcase is separate. The [destination diagnostic](../../tools/re/FH2_WORKFLOW.md#verify-an-earned-championship) checks the saved best and subsequent trip against the observed race rank.
- On a private copy of the earned arrival, the updated Shift build finished Festival Circuit eighth. Results showed 0/4 podiums. Continue returned to free roam and the closed save retained set 1 with best place 8 for event 217. Reload preserved 33,700 CR and 1,524 XP. See the local `.local/tooling/pod-run1` capture. This isolated check used skipped intro movies and cannot establish fresh-profile continuity or a retail payout formula.
- A separate fresh opening with the intro enabled reached the festival, selected the Supra and drove to Castelletto (`.local/tooling/pod-fresh1`). A copy reloaded with 28,300 CR and 1,011 XP and earned P8 on event 217 (`assist1`). A replay on the earlier earned branch retained P8 and 0/4 (`pod-run3`). On the next reload the full map showed Festival Circuit P8, the trigger offered Festival Circuit and the minimap marker overlapped the car at the trigger (`menu1`). The UI4 intro now brings the difficulty panel on-screen. The right-hand bonus text still overlaps.
- The independent four-second session skill timer could pay raw samples in addition to the shared tracker. Two replay checks failed across Continue (`menu2`, `menu3`). The tracker now owns banking. Raw samples still reach challenges.
- The following private controller chain used the earned `menu1` save and New Racer selected via the UI. Each row was a separate launch on the same frozen build. The next row reloaded the preceding closed balance. Amounts include driving and skills. These are Shift observations. The original closed recordings establish the negative case only.

| Run | Event | Finish | Distinct podiums | Closed CR | Closed XP |
|---|---|---:|---:|---:|---:|
| bank1 | Festival Circuit 217 | 1 | 1 | 57,700 | 5,524 |
| bank2 | Festival Circuit 217 | 1 | 1 | 72,700 | 8,024 |
| bank3 | D'oro Cliff Race 5 | 2 | 2 | 87,300 | 10,823 |
| bank4 | D'oro Cliff Race 5 | 1 | 2 | 102,400 | 13,673 |
| bank5 | East Park Trail 240 | 8 | 2 | 108,000 | 15,120 |
| bank6 | East Park Trail 240 | 2 | 3 | 121,600 | 17,849 |
| bank7 | Fattoria Sprint 223 | 8 | 3 | 128,100 | 18,799 |
| bank8 | Fattoria Sprint 223 | 1 | 4 | 188,100 | 29,541 |

The fourth distinct podium added championship 10109 once and activated set 3, San Giovanni. The displayed race plus bonus was 60,000 CR and 10,500 XP. The extra 242 XP in the session delta is outside the displayed award. Retail payout, standings and difficulty scaling remain unverified.

The next launch (`bank9`) restored 188,100 CR and 29,541 XP and drove 5.7 km to San Giovanni. The closed save retained the four best places, championship 10109 and wristband 1. It marked hub 8 visited and unlocked, with 188,600 CR and unchanged XP. The picker offered East Wall Scramble at 0/4. A copy of that save (`trip2`) reloaded those balances, selected the same event on the map, displayed the same activation prompt and started route 181. Winning event 797 earned 1/4 in set 3. The previous championship stayed recorded once. The player arrow obscures the minimap marker at the trigger.

The qualifying branch was repeated from `bank7` after the HUD change (`trip1`). Both messages use the same UI4 CombinedNotification group. The trophy notification now clears before San Giovanni directions appear. The replay again added one championship. The separate XP delta outside the displayed award was 219 on this run. See the private `castelletto-podiums-v3` claim for the underlying controller chain. The build reader changed between audits. The successor pins the reader and verifies the same mounted database digest and all five original snapshot digests.

The legacy Sisteron import has no set ID. Both sets 4 and 11 visit the same hub. The saved position lies inside the mounted Citadel Circuit activation for event 443, which also appears in its historical event list. Recovery uses this combination when there is no explicit set or active series. This is a Shift compatibility decision. Historical events alone grant no trophies. The fixed replay reaches route 411 again, but the car hits the wall before the original tunnel checkpoint.

**Regression audit — SMOKE_ONLY (PARITY FAIL — GAPS OPEN).** The private `legacy-seven` suite met zero strict gates across seven timelines. Boot, hub and garage met smoke thresholds. The verifier bracketed all 47 checkpoints with no trace errors. Its gate verdict is invalid. The earlier `trip-seven` run recorded continuous comparisons for all seven. The final build recorded continuous video for Citadel and checkpoint images for every timeline. The private runs leave tracked results untouched.

| Axis | Evidence and remaining gap |
|---|---|
| World and festival | Roadside props and barriers differ on the coast. The garage backdrop and scenery layers differ. |
| Spawn and trajectory | Citadel starts on the mounted grid. At the tunnel checkpoint Shift is stationary against a wall and the original car is moving at 160 km/h. Trace the first divergence before tuning AI or collision. |
| Lighting, materials and flicker | The coast has darker shadows in Shift. Citadel shows brighter orange paint and a strong warm headlight patch. A 15 fps coastal video sample failed the flicker diagnostic. Camera movement and the recording rate prevent treating it as a controlled 60 Hz burst. |
| UI4 and loading | The calibration image and controls differ. Garage tiles use different art. The rewind checkpoint remains on the map. Resolve the first missed map transition before evaluating rewind behavior. |
| Audio and events | Citadel envelope correlation was 0.688 and octave delta 7.83 dB. Free roam correlation was 0.131. Divergent actions can change which cues play. The captures do not isolate an individual cue or prove results audio is fixed. |

- TU2's loose `Anthem/Anthem_DestinationAreas.xml` overrides the same member in the disc's `gamemodes.zip`. The road-trip location ID binds the area to a position in `GameObjs.xml`. Entering the authored 350 m sphere at up to 500 mph discovers Castelletto without input. The separate hub interaction uses a 25 m sphere, a 50 mph speed cap, and a button press. The opening flow offers event selection through the map.

## Course and presentation observations

- Before A1, race setup generated gates every 250 m while open-route arches used 65 + 180 × n metres and independent widths. A player could follow the visible course and miss the enforced one. [Championship setup](../../apps/carview/titles/fh2/fh2_director_events.cpp#L207) now supplies the gates used by [arch rendering](../../apps/carview/titles/fh2/fh2_gps_checkpoints.cpp#L471).
- Reproduce the census by joining `DestinationEvents.EventId → Races.EventId → Tracks.Id` via `Races.TrackId`. Read each `Tracks.RouteId` from mounted `tracks/Anthem/Ribbon_00/TrackRoute{id}.xml`. The 54 distinct disc routes contain 666 `NamedTransform` elements with `isCheckpoint=1`, all named `route_waypoint_NN`. Check TU overlays, including route 2183. The first set has 10, 12, 12 and 11 flags in the event order used above. These are source counts, not proof of the enforced gate count.
- [Route parsing](../../libs/race/src/route.cpp#L171) now retains checkpoint and road-width flags. [FH1](../../libs/race/src/street_line.cpp#L184) looks for `route_checkpoint_NN`. Preserve both formats. TU2 defaults missing `isCheckpoint` to false and `useRoadWidth` to true. The traced lateral offset is four times the authored width. For 28 gates across events 92, 544, 561 and 811, verify whether road narrowing affects collision as well as visual placement. On route 4251 waypoint 10 remains navigation geometry between gates 09 and 11.

### implementation record · Dec 11

**SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**. All 118 non-corpus tests and the mounted gameplay corpus succeeded. The seven live comparisons produced 0/7 smoke and 0/7 strict successes. The local `.local/a1/regression/scorecard.json` reports `overall_gates_passed=false`. The eligibility label alone does not authorize new timelines.

| Work | Evidence from this pass | Remaining check |
| --- | --- | --- |
| Ordered course | The mounted ISO + TU2 corpus test resolves 54/54 destination XML and OWT pairs and 666 flagged gates. On each route the last flag matches the finish. RaceDirector and championship arches share gate identity, position, direction and width. | Trace the optional road-width adjustment. Verify wrong-way, reset and rewind on live circuits and cross-country. Non-championship navigation still has separate paths. |
| Controller run | An earned fourth-race save completed D’Oro Cliff Race and advanced to set 3. The initial run used the previous width tolerance. Rechecking its telemetry against the traced width conversion gives 11/11 ordered forward crossings, maximum lateral offset 4.85 m. | Replay the final width build from an empty profile and compare AI completion and collision counts. |
| AI | Shared FH1 wheel-angle pursuit, speed-sensitive steering lock and curve-speed calculation now drive grid lanes. Unit coverage includes a 12 m radius and different sample spacing. | Compare crashes, resets and overtakes with the same field and difficulty. A player finish cannot establish opponent reliability. |
| Contact shadow and lighting | The player shadow uses a centre and eight terrain samples. Foliage blends cascades and fixture lights fade before distance culling. Shader manifest, receiver and light falloff tests cover these paths. | A moving-window burst failed flicker detection. Repeat with synchronized consecutive frames and a stable camera, then check crests and moving light boundaries. Light-slot replacement remains a potential discontinuity. |
| Streaming | First-pass reads of 192 matching compressed Anthem members (2,741,084 bytes) took 1,413 ms on the HDD ISO and 59 ms on NVMe bin.zip. Both warm reads took about 1.2 ms. The [async host](../../apps/carview/render/scene_host_async_world.cpp#L193) can also defer a ready swap behind queued texture uploads. | The read probe used a synthetic access order without cache eviction. Compare matched gameplay on both drives before changing the queue or blaming storage alone. |
| Results and pause | Removed the credits scene overlapping rows. All eight rows were visible. Live 48 kHz capture with radio off showed silence during settled pause at 3,774 RPM and driving audio after resume. | Reward text remains small. Validate the separate breakdown page, unfinished AI times and results audio. The 90 s tap ended before the finish on the long run. |

For the mounted regression, set `SHIFT_FH2_ISO` and `SHIFT_FH2_TU` to the disc and update paths, then run `ctest --test-dir build -R fh2_gameplay_corpus -V`. The test reads the effective database separately from the title catalog and checks the actual route loader. Local evidence is in `.local/a1/` under `race/`, `crossings.json`, `pause/`, `final-corpus.log` and `regression/`.

### follow-up · Continue and live diagnostics

See the [tooling measurements](FH2_PORTING_TOOLING.md) before tracing collision residency. It covers the TU2 export aliases, asset precedence and clock alignment issues in the current oracle.

[Restore](../../games/fh2/src/fh2_session.cpp#L225) keeps the legacy hub and recovers event eligibility without turning a visit into a pending invitation. A new arrival clears the dismissal. Back from the destination picker records dismissal in the native save. A previously earned explicit arrival with no dismissal still offers selection on Continue. That last case preserves Shift behavior pending a matching TU2 first-arrival reload capture.

Verified with isolated copies of earned saves. The Sisteron save reached the HUD and moved after migration and another restart. An earned Castelletto arrival offered selection. Back, exit and Continue returned to driving without opening the picker. Both reload drives exceeded 20 km/h without starting a race. The garage timeline swapped the Audi for the Corvette and drove away. The rewind timeline remained on the map and did not verify rewind.

To reproduce, set these environment variables to distinct writable paths before starting the normal windowed executable. Leave them unset for regular play.

| Variable | Measurement |
| --- | --- |
| `SHIFT_STREAM_TRACE` | Appends one row per completed async request. Each row ends at renderer swap or a reported failure. Phase times include worker dispatch, collision and visual gather, triangle conversion, geometry build and texture enqueue, stage, poll, ready wait, commit and swap. The worker's mount range reads are nested in those phases. They include lock and cache effects. A swap does not establish when every surface was visible. |
| `SHIFT_RACE_INCIDENTS` | Creates a new file per launch. Records fixed-step body and vehicle contact events and progress at 10 Hz plus gate, miss and finish transitions. Slot zero is the player. Clock rollbacks split runs. Read after exiting the game. |

```powershell
python tools/parity/summarize-streaming.py --min-speed-mps 5 hdd.csv nvme.csv
python tools/race/incidents.py championship.csv --out incidents.json
python tools/race/test_incidents.py
```

Use the matching extracted XML tree under `.local/truth/fh2/assets` or supply `--assets`. TU2 `HorizonFeats.xml` gives 12 m/s for world and car skill breaks. This is only a severity reference. ISO `AIRacing.xml` supplies the default slow and fall thresholds (below 3 m/s for 25 s and below Y = −50). Count a continuous pair overlap with impulse once. World contacts include landings. Report missed gates, slow timeouts and falls separately. Stop at the player finish because the results flow freezes the field.

### baseline · first championship before field collision changes

One continuous windowed controller run began at a copy of the earned Castelletto arrival. The player followed the four OWT routes through the regular picker, grids and results. Results advanced the native career to set 3 with 136,900 CR and 19,348 XP. The run used the NVMe copy of the disc with TU2. The seven retail comparisons ran concurrently in isolated profiles, so use the separate storage runs for timing comparisons.

| Route | Player finish (s) | AI finishers | AI falls | AI world impacts | AI pair impacts | AI missed-gate onsets |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 243 (3 laps) | 413.25 | 0/7 | 7 | 1 | 0 | 7 |
| 2264 | 243.14 | 0/7 | 7 | 0 | 0 | 5 |
| 4151 | 293.56 | 0/7 | 7 | 0 | 0 | 7 |
| 4251 | 277.29 | 0/7 | 7 | 1 | 1 | 7 |

The player missed no gates and recorded no car contacts. Only the first world impact (27.90 m/s) exceeded the TU2 skill-break threshold. Missed gates can follow loss of ground. Do not add these columns together as a crash count.

**Original failure.** All 28 opponents lost wheel contact 29–46 seconds into their races, 359–485 m from the player. The original player-led 500 m window tested cell centers against the predicted focus. The next cells on the opponents' paths had centers 510–549 m from the estimated active focus. The player later traversed each area with contact. All cars shared one ground, with missed-checkpoint recovery only for the player.

This was a spatial diagnosis. Matching requests to 10 Hz player samples and estimating ground commit from total time less renderer swap implicated tiles 1215 and 1425, 3041, 2752 and 2885, then 355 in the disc's `Anthem_track_00.col`. These IDs came from looking about 5 m beyond the last wheel contact. They were never observed directly in the retail active set.

The local evidence is under `.local/a1b/` in `incidents.json`, `series/boundaries.json`, the four `series/results-*.png` captures and `series/after-*.txt` saves. The seven follow-up comparisons produced 2/7 smoke successes (festival hub and garage), 0/7 strict and `overall_gates_passed=false`. **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**.

### baseline · storage and engine time

Four separate windowed starts used copies of the same earned fourth-stage save, TU2 overlay, ISO contents, Supra, controller follower and first 1.65 km of route 4251. Order was HDD, NVMe, NVMe repeat, HDD repeat. First runs used newly copied images with unbuffered copies and no forced OS cache eviction. All four recorded nine swaps, 3,195 worker range reads and 34,736,704 requested bytes. Corresponding request positions were within 1.53 m. Each run reproduced seven AI falls.

| Median milliseconds per swap | Request to swap | Mount reads | Gather | Triangle conversion | Geometry build and texture enqueue | Outside measured reads |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| HDD first | 1344 | 135 | 407 | 284 | 564 | 1252 |
| NVMe first | 1278 | 30 | 363 | 259 | 562 | 1246 |
| NVMe repeat | 1281 | 6 | 344 | 247 | 568 | 1273 |
| HDD repeat | 1276 | 7 | 353 | 250 | 574 | 1273 |

Read timings overlap worker phases. Compute outside-read time per request before taking medians. Across the first nine swaps, the HDD incurred 885 ms more measured reads and 854 ms more total elapsed time. Even on warm storage about 1.27 seconds per swap remained. No request in these drives waited for the texture backlog or a previous GPU upload. The measurement ends at renderer handoff. A specific visible hole still needs a visibility capture.

Local data is in `.local/a1b/comparison.json`, `drive-*/stream.csv` and `drive-incidents.json`.

### follow-up · collision and recovery across the field

TU2 static inspection shows a sparse COL grid and reference-counted FIZ residency driven by zone demand. It does not establish the exact zones requested for each car. Shift [retains course collision](../../libs/world/src/mesh_collision_world.cpp) from grid preparation to route change. It sweeps the ISO OWT line through the COL grid and includes one adjacent cell in each direction as a safety margin. Wheel rays and body queries share this ground plus a player-local window. Visual swaps cannot evict the route. The margin is a Shift policy. Very distant off-course excursions still need coverage checks.

[Field preparation](../../apps/carview/runtime/race_field.cpp) reads the mounted AIRacing profile and GlobalRegistry. The fall check requires both Y below −50 m and downward speed of at least 10 m/s. A reset stays pending while the player is within 200 m of either source or destination. [Recovery](../../libs/race/src/opponent_recovery.cpp) uses dense OWT samples for stuck and fall placement and preserves the earned gates. Mapping those samples to TU2's runtime waypoint ring and matching every mode exclusion remain open. See `.local/a1c/trace.md` for the local binary and disc evidence.

One continuous windowed replay from a copy of the earned Castelletto arrival used the original controller follower, mounted disc with TU2 and unchanged AI steering. The player finished all four events. The save recorded championship 10109, destination event set 3, 62,650 CR and 6,798 XP. None of the 28 opponent starts produced a fall or a missed gate.

| Route | Player time (s) | AI finished by player finish | Stuck recoveries | AI world contacts (above band) | Racing AI pairs (above band) | Both finished (above band) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 243 | 420.67 | 7/7 | 0 | 0 (0) | 0 (0) | 0 (0) |
| 2264 | 243.26 | 7/7 | 0 | 14 (0) | 10 (0) | 626 (6) |
| 4151 | 294.73 | 6/7 | 3 | 63 (3) | 122 (2) | 13 (2) |
| 4251 | 277.85 | 7/7 | 2 | 14 (2) | 17 (1) | 228 (8) |

The remaining racer on 4151 was moving at 45.49 m/s on four wheels when scoring stopped. The 12 m/s band is a TU2 skill threshold. World contacts include landings. Pair counts classify each continuous overlap at peak impulse-producing closing speed. There were zero mixed-finish AI contacts and one below-band player contact. Trace what TU2 does with finished cars before interpreting the 867 post-finish contacts. Investigate slots 5 and 7 on 4151 near X 7126, Z −6181 at 180–184 s, where both required recovery. On 4251, slot 2 hit the world at 16.90 m/s at 103.90 s and reset at 128.97 s. Slot 6 hit at 12.56 m/s at 112.20 s and reset at 137.14 s. Both normals were nearly horizontal. Inspect collision surfaces and the intended line there before changing steering.

Reproduce the analysis with `python tools/race/incidents.py .local/a1c/series/ai.csv --out .local/a1c/incidents.json`. Recovery placements are in `series/stdout.log` under the same evidence directory. The seven live comparisons yielded three smoke successes (hub, championship entry, garage) and zero strict successes. Arrival had a black prompt frame. The harness changed during the campaign and six reports lack the new manifest. Keep `regression/observations.json` separate from certified evidence. **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**.

### follow-up · geometry preparation

The shared world path now preserves source indices and reuses packed vertices within draws. It still prepares adjacent windows separately. Two isolated 1.65 km drives from the same earned route 4251 save and NVMe image produced nine driving swaps each. Corresponding request positions were within 1.40 m of baseline. Median triangle counts stayed within 0.03%. Worker reads changed from 3,195 to 3,129 and 3,128 with the new collision residency, so this compares the combined changes.

| Median ms | Request to swap | Reads | Gather | Triangle conversion | Build and texture enqueue |
| --- | ---: | ---: | ---: | ---: | ---: |
| Previous NVMe repeat | 1281 | 6 | 344 | 247 | 568 |
| New first | 887 | 6 | 371 | 160 | 253 |
| New repeat | 838 | 7 | 362 | 149 | 238 |

Request to swap fell by 31–35%. Gather is now the largest measured phase. Profile reuse across adjacent windows and capture first-visible geometry during driving before declaring the pop-in fixed. See `.local/a1c/comparison.json` and the corresponding `drive-*/stream.csv` files.

## Entry and progression

- [Entry](../../apps/carview/titles/fh2/fh2_director_input.cpp#L485) matches translated names, deduplicates car models and offers any owned car when eligibility is empty. [Series choice](../../apps/carview/titles/fh2/fh2_director_world.cpp#L673) uses the active car. [Grid selection](../../apps/carview/titles/fh2/fh2_director_events.cpp#L76) can override the bucket by label. [Entry UI](../../apps/carview/titles/fh2/fh2_retail_race_scenes.cpp#L349) uses a fixed ticket and zero completed divisions.

- [Destination finish awards](#castelletto-offline-awards) supersede the old 15,000 CR floor and 2,500 XP estimate on mounted races. The three `RoadTrips` rows have separate CR/XP awards of 30k/10k, 40k/15k and 50k/20k. Check their actual payment points separately.

The [catalog join](../../games/fh2/src/fh2_catalog.cpp#L1608) reads the regular itinerary. [Progression](../../games/fh2/src/fh2_road_trip.cpp#L357) can advance on a loss and clears the destination after the last set. [Map and activation](../../games/fh2/src/fh2_road_trip.cpp#L475) require a positive set. The [default finale gate](../../games/fh2/include/games/fh2/fh2_road_trip.h#L147) requires 15 completions. **One series per regular stop exhausts the current itinerary after 12.** This is a reachability risk. Repeats, other menus and retail trophy semantics need verification.

| TU2 data observed | Decision to trace |
| --- | --- |
| In trip and destination order the sets are 1/3/4/5, 6/2/7/10 and 9/11/12/8. Each has `TrophiesRequired=4`. | What earns a trophy, what resets per trip, whether a loss advances and when another division can be played |
| Set 0 is Festival Return, road trip −1, with `TrophiesRequired=6`. There are 48 Campaign rows, 4 Showcase, one Heats (208) and one Final (201). | Distinguish a valid zero ID from missing save data. Trace the festival return, Heats, Final, awards party, replay and post-game unlock conditions. |
