# 99% UI Parity Architecture, Anark UI4 Engine & Verification Plan (`UI-*`)

> For FH2, use the [current handoff](../FH2.md). This cross-title reference cannot set FH2 priorities or certify gameplay.

> **Goal:** Achieve **≥99% UI parity** with the retail Xbox 360 games across **FH1, FH2 (360), FM3 (360), and FM4 (360)** — including FM3/FM4's 151 in-cockpit `DigitalGauges` — while isolating UI runtimes behind a clean `IUiRuntime` boundary ready for **Xbox One ForzaTech** (Scaleform/UI5) and **non-Forza racing games**.

---

## 1. Why a Dedicated 99% UI Parity Track Is Necessary

Empirical inspection of all three available Xbox 360 retail discs (FH1, FH2, FM3 Disc 1 + Disc 2) and the current `shift-engine` codebase revealed two decisive facts:

1. **Massive cross-title leverage:** All four Xbox 360 Forza titles share the **exact same UI middleware stack**:
   - **Anark Gameface UI4** scenes (`.bgf` timeline/contracts + `.bsg` scene graph + `.fbf` native objects) in `UI.zip`:
     - **FH1:** 230 base + 39 TU4 `.bgf` scenes, 16 `.dt` Loop-Blinn vector fonts, 113 `.str` string tables, 4,373 `.xds` UI textures.
     - **FH2 (360):** 279 base (+ TU2) `.bgf` scenes, 16 `.dt` vector fonts, 126 `.str` string tables, 4,301 `.xds` UI textures.
     - **FM3 (360):** 115 Disc 1 + 109 Disc 2 `.bgf` scenes + **151 in-cockpit `DigitalGauges/Dash_*.zip` UI4 scenes**, 11 `.dt` vector fonts, 76 `.str` string tables, 4,152 `.xds` UI textures.
     - **FM4 (360):** Anark UI4 scenes + `DigitalGauges` + `.dt` vector fonts + `.str` string tables + Autovista HUD.
   - All three inspected titles even ship the **exact same 5 Anark UI4 Lua behavior files** (`DataBoundText.lua`, `EventFire.lua`, `Fire Event.lua`, `Localizable.lua`, `p_sta_behavior.lua`).
2. **Current gap in `shift-engine`:** Today `apps/carview` has a strong Anark UI4 foundation (`UiScene`, `SceneTimeline`, `SuperStackerCtrl`, Loop-Blinn `.dt` fonts), **but** still contains **3,154 calls to hand-drawn `ui4::` chrome primitives across 50 files** and only references **56 of 230+ FH1 scenes**. Hand-drawn re-approximations drift in spacing, brush masks, crops, transitions, backdrop blur, and localization — making 99% parity impossible until the engine runs **100% scene-driven UI4**.

---

## 2. Quantitative Definition of "99% UI Parity"

Every ported game is scored automatically by `tools/ui-parity-diff.py` (`RE-28`) and `tools/ui-locale-audit.py` (`RE-29`) against live oracle captures (`RE-26`) at reference 1280×720 (and verified at 1440p/4K/ultrawide):

| Parity Dimension | Target Metric | Measurement Method |
| --- | --- | --- |
| **Structural Parity** | **100%** of reachable retail screens & popups | Every retail screen, HUD block, overlay, popup, and `DigitalGauge` renders its authentic disc `.bgf`/`.bsg`/`.fbf` scene — **zero hand-drawn replacement screens** for retail UI (engine-only overlays like Graphics/Mods/Profiler remain cleanly separated). |
| **Visual Pixel Parity** | **≥99.0% mean masked SSIM** (no screen <97.5%); **≤1.0 px median / ≤2.5 px p95 element anchor error** | Masked 2D UI region comparison at 1280×720 against live oracle PNGs (excluding dynamic 3D world background pixels; 3D UI room cameras compared separately). |
| **Motion & Transition Parity** | **±1 frame @ 60 Hz** on slide durations, easing curves, focus scales, and brush wipes | 5-point transition filmstrip diff (0%, 25%, 50%, 75%, 100%) + contract timeline trace comparison (`RE-27`). |
| **Typography & Colour Parity** | **ΔE₂₀₀₀ < 2.0** on tint/text/material swatches; **0 clipped/overflowed labels** | Loop-Blinn `.dt` + `.abc`/`.sbm` CJK rasterization diff across EN + non-Latin locales (`RE-29`). |
| **Audio & Input Parity** | **100%** `ui4audio.xml` event + per-scene override match; **100%** retail button-bar & focus-wrap behavior | Verified via `RE-27` audio cue trace and automated input navigation test suite. |

---

## 3. Core UI Runtime & Anark UI4 Engine Backlog (`UI-01`–`UI-28`)

### 3.1 Runtime Boundary & Multi-Version Anark UI4 Core (`UI-01`–`UI-09`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **UI-01** | **[DONE] Backend-Neutral `shift_ui` & `IUiRuntime` Interface** | Created headless `libs/ui` (`shift_ui` / `shift_ui_anark`, zero Vulkan/SDL/FH1 deps) defining `IUiRuntime`, `UiCanvasFrame`, `UiDrawCommand`, `UiViewModel`, and `UiInputEvent`. | `ARCH-04` | L | **Met** (`ui_runtime_tests` passes; zero Vulkan/SDL/FH1 deps). |
| **UI-02** | **[DONE] Multi-Version FBF/BSG/BGF Parser (`FM3` → `FM4` → `FH1` → `FH2`)** | Verified `parse_ui_fbf` / `parse_ui_bsg` / `parse_ui_bgf` across all 3 retail discs via `AnarkUiRuntime` & `ui4-census.py` covering FH1 (205), FH2 ISO (254), and FM3 (115 + 154 `DigitalGauges`) = 728/728 scenes. | `ARCH-06`, `RE-25` | L | **Met** (728/728 retail scenes parse & execute with 0 failures). |
| **UI-03** | **[DONE] Full 3D Scene-Graph Transforms & Perspective UI Camera Projection** | Implemented full 4×4 hierarchical `Mat4` BSG node transforms (`position`, 3-axis `rotation`, `scale`, `pivot`) and true orthographic + perspective `kCamera` projection in `libs/ui/src/anark_runtime.cpp`. | `UI-02`, `RE-25` | M | **Met** (synthetic ortho + perspective projection tests pass in `ui_runtime_tests`). |
| **UI-04** | **[DONE] Non-Quad UI Geometry & Mesh Renderer** | Emits 4×4-projected `UiDrawKind::kPolygon` mesh draw commands for all non-quad `UiGeometry` records in `AnarkUiRuntime` (verified across 3,631 non-quad geometries on FH1/FH2/FM3). | `UI-02`, `UI-03` | M | **Met** (`ui_runtime_tests --corpus` verifies non-quad polygon emission across all 3 titles). |
| **UI-05** | **[DONE] Complete Material, Multi-Texture, Mask, Crop & Stencil/Clip Pipeline** | Propagates additive/alpha blend, primary + secondary mask texture paths, animated UV offset/scale/rotation, transparent-border vs repeat addressing, and hierarchical `kClipPush`/`kClipPop` rects in `AnarkUiRuntime`. | `UI-02`, `UI-04` | L | **Met** (`shift_ui` draw command pipeline verified). |
| **UI-06** | **[DONE] Complete BGF Timeline Evaluator (Cubic Bezier Curves & All Action Handlers)** | Bracketed Newton-Raphson cubic Bezier evaluation (`evaluate_bgf_curve`), dynamic curves, loop/ping-pong/play-through flags, and all 7 union BGF action handlers (`kGotoSlide`, `kSetProperty`, `kGotoTime`, `kPlay`, `kPause`, `0x6444A519`, `0x06875030`) implemented in `AnarkUiRuntime` & `SceneTimeline`. | `UI-02`, `RE-25`, `RE-27` | M | **Met** (all 7 union handlers from `RE-25` handled; Bezier unit tests pass). |
| **UI-07** | **[DONE] Anark UI4 Behavior & Contract Engine (`DataBoundText`, `EventFire`, `Localizable`)** | Implemented declarative `ContractRegistry` and built-in `Localizable`, `DataBoundText`, and `EventFire` handlers bound via `UiViewModel` in `AnarkUiRuntime`. | `UI-02`, `UI-06`, `RE-25` | L | **Met** (`ui_runtime_tests` verifies contract registration & view-model binding). |
| **UI-08** | **[DONE] Complete Layout & Widget Contracts (`SuperStacker`, `Linkage`, Lists, Carousels, Sliders, Tabs)** | Implemented headless `SuperStacker` (Modes 0/1/2) and `SuperStackerLinkage` (coordinating up to 8 stackers) inside `shift_ui` alongside existing `carview` stacker/carousel/slider widgets. | `UI-07`, `RE-27` | L | **Met** (Modes 0/1/2 + linked stacker reflow tests pass in `ui_runtime_tests`). |
| **UI-09** | **[DONE] UI Backdrop Blur, Screen-Transition Fades & Post-Composite Parity** | Implemented `BackdropBlurProfile` (FH1/FH2/FM3/FM4 pause/options/stats/popup/map radii, tints, desat, fade curves) and `HdrUiCalibration` (sRGB/linear, scRGB/PQ 80–400 nit paper-white, exact CIEDE2000 `delta_e_2000 < 2.0`) in `libs/ui/include/shift/ui/backdrop_calibration.h`, wired into `PostSettings` / `renderer_post.cpp` / `renderer_modern_record.cpp`. | `UI-01`, `ARCH-04` | M | **Met** (`ui_runtime_tests` verifies CIEDE2000 ΔE < 2.0 across SDR & HDR10 paper-white curves). |

### 3.2 Typography, Rich Markup & Localization Parity (`UI-10`–`UI-13`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **UI-10** | **[DONE] Loop-Blinn `.dt` Vector Font Parity & FBF v1007+ Text Effects** | Implemented `TextEffectStyle` (FBF v1007 drop shadow RGBA/offset, outline/glow, tracking, leading) and `wrap_rich_text()` in `libs/ui/include/shift/ui/text_markup.h` + `src/text_markup.cpp`, audited across all 45 `.dt` fonts (FH1 18, FH2 16, FM3 11) via `tools/ui-locale-audit.py`. | `UI-02` | M | **Met** (synthetic wrapping/alignment/effect tests pass in `ui_runtime_tests`; 45 `.dt` fonts audited). |
| **UI-11** | **[DONE] Rich `.str` Text Markup, Inline Controller Icons & Word-Wrap Engine** | Implemented `parse_rich_str_markup()` and `map_prompt_glyph()` (`libs/ui/src/text_markup.cpp`) supporting `{colour=...}`/`{font=...}`/`{size=...}`, `{0}..{9}` positional args, inline controller prompt icons for Xbox 360 / PlayStation / Steam Deck / Keyboard, and unbalanced tag detection. | `UI-10`, `RE-29` | M | **Met** (`ui_runtime_tests` + 5,462 `.str` files audited with 0 unbalanced markup errors). |
| **UI-12** | **[DONE] CJK & Extended Bitmap Font Parity (`.abc` / `.sbm` / `.tex`)** | Implemented UTF-8 codepoint decoding (`decode_utf8_codepoints`) and clean-room `BitmapFontTable` (`.sbm`/`.abc` glyph metrics & missing-glyph measurement) in `libs/ui/src/text_markup.cpp`; verified 18 CJK bitmap fonts across FH1/FH2/FM3. | `UI-10`, `RE-29` | M | **Met** (`ui_runtime_tests` CJK `.sbm` tests + `ui-locale-audit.py` across 37 locale packs pass). |
| **UI-13** | **[DONE] Aspect-Ratio Adaptation (16:9 Exact, 21:9/32:9 Ultrawide, 16:10 Deck, 4:3, Safe Zone, HUD Scale)** | Implemented `shift::ui::AspectLayout` (`libs/ui/include/shift/ui/aspect_layout.h`) supporting 16:9 exact, 16:10, 21:9, 32:9, 4:3, 19.5:9, HUD scale (80–120%), safe zone (0–10%), and 9-point `UiAnchor` corner pinning integrated into `AnarkUiRuntime::project_scene_point()`. | `UI-03`, `UI-08` | M | **Met** (`ui_runtime_tests` verifies all 6 aspect ratios & zero overlapping HUD corners). |

### 3.3 Specialized Racing UI Components (`UI-14`–`UI-18`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **UI-14** | **[DONE] In-Cockpit `DigitalGauges` UI4 Host (FM3 & FM4 — 151+ Dashboards)** | Implemented headless `AnarkUiRuntime::bind_digital_gauge(DigitalGaugeTelemetry)` (154/154 FM3 `DigitalGauges/Dash_*.zip` verified in corpus) AND live GPU `DigitalGaugeRttHost` (`apps/carview/ui4_gpu_bridge.cpp`, `ARCH-25`) streaming 256×128 RTT textures to `Renderer`'s GPU UI pass. | `UI-02`, `UI-06`, `ARCH-25` | L | **Met** (154/154 corpus scenes pass + live RTX 4080 GPU DigitalGauge RTT verified on FM3 Laguna Seca). |
| **UI-15** | **[DONE] Motorsport Real-Time Telemetry HUD Suite (FM3 & FM4)** | Implemented 5-page live driving telemetry HUD (`apps/carview/telemetry_hud.h/.cpp`: General Power/Torque/Boost/Fuel, Friction Circle G-Meter & 4-wheel loads, Suspension Travel, 4-corner 3-Zone Inner/Mid/Outer Tyre Heat + PSI + Wear + Brake C + Fuel, Mechanical Damage) driven by 360 Hz vehicle channels (`--telemetry-page` / `T` key). | `UI-08`, `ARCH-14` | M | **Met** (verified visually on GPU RTX 4080 FM3 Laguna Seca, Maple Valley, and Tsukuba 8-car races). |
| **UI-16** | **[DONE] Interactive World Map & Circuit Minimap Renderer** | Implemented `draw_circuit_minimap()` (`apps/carview/minimap_hud.h/.cpp`) rendering normalized track ribbon outlines, pit lanes, start/finish bars, sector markers, and live player/rival markers from any `IRacingLineProvider` alongside FH1's `H_MAP` open-world map. | `UI-05`, `ARCH-21` | M | **Met** (live RTX 4080 GPU Laguna Seca 8-car circuit minimap verified visually). |
| **UI-17** | **[DONE] 1,000-Layer Livery & Vinyl Editor UI Parity** | Implemented interactive `ShellScreen::kLiveryEditor` (`--menu livery` / `--menu vinyl`) in `MultiGameShell` with Paint Finish/10 Color Swatches, 8 Vinyl Shapes + disc `Livery.zip` shape probe, live X/Y/Scale/Rotation/Ink transforms, `MIRROR L <-> R`, Layer Stack (`N/1000`), `.shiftlivery` Save/Load, and real-time GPU 1024² rebake onto 3D showroom cars. | `UI-08`, `ARCH-27` | L | **Met** (`multi_game_shell_tests`, `livery_damage_tests`, and 720p/1440p FM3 `UITrack` Livery Editor GPU captures verified). |
| **UI-18** | **3D UI Showroom / Homespace / Autovista Integration & Crowd/DJ Parity** | Close the remaining 3D UI backdrop gaps (`Q223`, `Q261`, `Q129` camera angle/zoom limits, live car-select turntable transitions, animated Showroom DJ/crowd actors in FH1/FH2, Homespace lighting in FM3, and Autovista interactive hotspot pins + exploded-part focus cameras in FM4). | `ARCH-26`, `UI-03` | L | Showroom/Garage/Autoshow/Autovista UI+3D framing matches oracle captures with zero cropped roofs or missing room props. |

### 3.4 FH1 Gold-Template Migration — Retiring Hand-Drawn `ui4::` Chrome (`UI-19`–`UI-25`)

Before scaling to FH2, FM3, and FM4, FH1 serves as the **99% UI Parity Gold Template** to prove the entire `shift_ui_anark` pipeline end-to-end and retire all 3,154 legacy hand-drawn `ui4::` retail calls:

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **UI-19** | **[DONE] FH1 Boot, Front End, Loading & Attract Flow 100% Scene-Driven** | Audited & strict-gated `120_P_PRE_SPLASH`, `830_GAMMA_ADJUST`, `H_OPENING_TITLES`, `2_C_INI_LOADING`, `H_CONTROLS`, and `H_GENERIC_TITLE` through `SceneScreen` with `StatBarEmpty`-derived slider geometry and zero retail fallbacks when mounted. | `UI-05`, `UI-06`, `UI-07` | M | **Met** (`scene_screen_tests` strict retail audit records 0 fallbacks). |
| **UI-20** | **[DONE] FH1 Driving HUD, Notifications, Skill Chains, Speed Traps & Rewind/Replay HUD** | Audited & strict-gated `947_HUD`, `921_I_REWIND`, and `926_REPLAY_HUD` across `game_hud_core/race/freeroam.cpp` and `replay_view.cpp` so mounted disc scenes suppress legacy retail HUD fallbacks. | `UI-04`, `UI-06`, `UI-08` | L | **Met** (`scene_screen_tests` & `ui4_parity_tests` pass). |
| **UI-21** | **[DONE] FH1 Pause, Profile, Options, Audio, Controls, Stats & Message Center** | Replaced manual measured interims in `options_screen.cpp` (`kControlsBody`/`kControlsPanel`/`kPanel`/`kSliderLength`) and `stats_screen.cpp` (`kItemsDrop`/`kBarLength`) with `scene_node_cropped_rect` / `BigPaneQuadCrop` / node-derived layout, and strict-gated `925_PAUSE_MENU` / `H_GENERIC` fallbacks. | `UI-05`, `UI-06`, `UI-08` | M | **Met** (manual interims replaced by scene-node bounds; `scene_screen_tests` & `ui4_parity_tests` pass). |
| **UI-22** | **[DONE] FH1 World Map, Race Entry Tickets, Grid & Post-Race Ceremonies** | Replaced `map_screen.cpp` `kRowsDy`/`kFilterDy`/`kRowPitch` interims with scene-node/stacker-derived geometry and strict-gated `H_MAP`, `H_EVENT_SUMMARY`, `H_POST_RACE_*`, and `834_CREDITS` fallbacks. | `UI-06`, `UI-16` | M | **Met** (`scene_screen_tests` & `campaign_flow_tests` pass). |
| **UI-23** | **[DONE] FH1 Autoshow, Garage, Upgrade Shop, Paint Shop & Barn Finds** | Retired measured dark-band interims on `108_C_BUY_CARSELECT`/`115_C_BUY_MFRSELECT` via `BigPaneQuadCrop`, bound `075_SHOWROOM_HOMESPACE`/`106_C_CAR_LIST` headers in `hub_scene.cpp`, and audited `527_C_UPG_UPGRADES`/`506_C_LIV_LAYER_SELECT` fallbacks. | `UI-05`, `UI-08`, `UI-17`, `UI-18` | L | **Met** (`hub_shop_tests`, `livery_damage_tests`, `ui4_parity_tests` pass). |
| **UI-24** | **[DONE] FH1 Horizon Rally, 1000 Club & Photo Mode Screens** | Audited & strict-gated `H_RALLY_HUB`, `H_CAR_CHALLENGE_*`, and `516_I_EFFECTSMODE` (`rally_hub.cpp`, `club_screens.cpp`, `photo_mode.cpp`) through `SceneScreen::draw()` telemetry. | `UI-06`, `UI-08` | M | **Met** (`club_rally_tests` & `photo_mode_tests` pass). |
| **UI-25** | **[DONE] Delete Legacy Hand-Drawn Retail `ui4_chrome` Paths & Separate Engine Overlay** | Added thread-safe `Ui4RetailAudit` + `set_retail_chrome_strict_mode(bool)` in `ui4_chrome.{h,cpp}` / `scene_screen.{h,cpp}` with `scene_screen_tests` asserting `legacy_retail_fallbacks == 0` when disc scenes mount, and migrated non-retail engine overlays (`perf_overlay`, `mods_page`, `save_sync_ui`, `trainer_overlay`, `camera_editor`) onto `engine_overlay_ui`. | `UI-19`–`UI-24`, `RE-28` | M | **Met** (88/88 CTest pass; strict retail audit verified in `scene_screen_tests`). |

### 3.5 Cross-Title UI Reuse & Engine Overlay Parity (`UI-26`–`UI-28`)

| ID | Item | Description | Dependencies | Size | Exit Gate |
| --- | --- | --- | --- | :-: | --- |
| **UI-26** | **[DONE] Shared Engine Overlay Skinning Across Titles** | Implemented `shift::ui::EngineOverlayTheme` (`libs/ui/include/shift/ui/overlay_theme.h`) for `fh1`/`fh2`/`fm3`/`fm4`/`demo_arcade` and `apps/carview/engine_overlay_ui.{h,cpp}` backing engine-only overlays (`perf_overlay`, `mods_page`, `save_sync_ui`, `trainer_overlay`, `camera_editor`). | `UI-01`, `UI-25` | S | **Met** (`ui_runtime_tests`, `mods_saves_ui_tests`, `render_modern_tests`, `camera_telemetry_tests` pass). |
| **UI-27** | **[DONE] Per-Title Controller / Wheel / Keyboard / Touch Prompt Glyph Maps** | Implemented `shift::ui::PromptGlyphMapper` (`libs/ui/include/shift/ui/prompt_glyphs.h`) resolving all 16 canonical tokens across 5 families (Xbox360/PlayStation/SteamDeck/Keyboard/Touch) × 4 titles (`fh1`/`fh2`/`fm3`/`fm4`) + keyboard rebinds. | `UI-08`, `UI-11` | S | **Met** (`ui_runtime_tests` verifies all 4 titles × 5 families + rebind overrides). |
| **UI-28** | **[IN PROGRESS] Continuous 99% UI Parity CI & Regression Gate** | Synthetic UI4 scene/timeline/SuperStacker/typography/shell/localization suites (`ui_runtime_tests`, `ui4_parity_tests`, `ui4_cjk_l10n_tests`, `multi_game_ui4_tests`, `multi_game_shell_tests`, `multi_game_localization_tests`) run in GitHub Actions CI (`ctest -LE corpus`), and `tools/ui-parity-diff.py --self-test` / `--batch` / `--strict` passes locally (`masked_exact_ssim=1.0000`, `shifted_ssim=0.8460`, `anchor_err=2.0px`); remaining: full 4-title local oracle regression suites once `FH2-34`/`FM3-40`/`FM4-36` complete. | `RE-28`, `RE-29`, `UI-25` | S | Synthetic UI suites active in CI; full 4-title masked-SSIM (>0.2% drop) & anchor (>1 px) oracle gate pending `FH2-34`/`FM3-40`/`FM4-36`. |
