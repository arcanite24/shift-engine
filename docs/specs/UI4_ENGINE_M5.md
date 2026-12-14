# M5 — Shared Multi-Game Anark UI4 Engine & Retail Presentation Parity

> **Status:** Rev 1 — Formalized from pre-work codebase, mounted asset corpus, and TU2 Anark 4.0.7 audit against `main` commit `b91e761f`
> **Scope:** Unified, title-agnostic Anark 4.0.7 UI4 parser, runtime, layout/animation director, and Vulkan GPU renderer (`libs/ui`, `libs/fh1data`, `apps/carview/ui`, `apps/carview/render`, `apps/carview/shaders`) serving **FH2**, **FH1**, **FM3**, **FM4**, and **future ForzaTech / Anark UI4 titles**
> **Primary Goal:** Close the visual, layout, animation, transition, audio-event, and aspect-ratio parity gaps across FH2's UI4 screens and HUD — while consolidating `shift-engine`'s split UI4 stacks into one shared, data-driven, GPU-accelerated Anark 4.0.7 engine that renders real retail `.bsg` / `.bgf` / `.fbf` scenes with zero title-specific branching in shared layers (`Q015`) and net LOC reduction in `apps/carview/titles/fh2/` (`Q019`).

---

## 1. Executive Summary & Design Principles

### 1.1 Why M5 Must Be Built as a Shared Engine (Not More FH2 Screen Glue)

Direct binary inspection of mounted retail media confirms that ForzaTech Xbox 360 titles share **the exact same Anark Studio 4.0.7 binary asset pipeline**:

- **`.bsg` (Scene Graph):** Identical `FGBkranA` container, header `01040000`, version `(2, 2)` across 100% of mounted FH1 (`37/37`) and FH2 (`254/254`) scenes, and shared by FM3 and FM4.
- **`.bgf` (Behavior / Slide / Animation Graph):** Identical `AnarkBGF` container, header `01040000`, version `(3, 0)` across 100% of mounted FH1 (`39/39`) and FH2 (`285/285`) files.
- **`.fbf` (Forza Binary Flash / Scene Geometry & Materials):** Versions `1006` (`6`), `1007` (`81`), and `1008` (`175`) in FH2; version `1008` (`37/37`) in FH1.
- **`.bdf`:** Zero references in the repository or mounted FH1/FH2 corpora.

Despite identical retail formats, `shift-engine` currently suffers from **two half-wired parallel UI4 stacks** plus a **2D-only Vulkan UI pass**, causing FH2's menus, overlays, and HUD to rely on static sprite dumps, manual pixel-offset hacks, hard-snapped timelines, and missing transitions.

### 1.2 Mandatory Engineering Principles

1. **Data + Decomp First, Visuals Last:** Every parser field, animation curve, slide transition rule, contract layout rule, and UI audio cue must be resolved from mounted ISO+TU2 assets (`shift-re-tool explain --tu`, `ResPack.xml`, `ui_show_screens.xml`, `.fbf`/`.bsg`/`.bgf`) and verified against matching TU2 Anark 4.0.7 runtime routines (`.local/truth/fh2/index.sqlite3` + Ghidra TU2 + Lavender white-box traces via `tools/re/fh2_inspect.py`) before writing engine C++.
2. **One Unified Multi-Game Runtime (`Q015`):** All binary decoding, scene graph evaluation, timeline playback, slide/state transitions, `SUPER_STACKER` / `PROGRESS_BAR` / `SPINNER` / `SLIDER` / `SCROLL_BAR` / `LIST` contract execution, rich text markup, aspect-ratio framing, UI audio event emission, and Vulkan UI4 rendering live strictly in title-agnostic `libs/ui/` and `apps/carview/{ui,render,shaders}/`. Zero title enums or hardcoded screen names in shared engine code.
3. **Retire-Before-Build (`Q019`):** `apps/carview/titles/fh2/` is hard-frozen (`forbid_new_files: true`, current ceiling `15,520 LOC` across `43` files) and `games/fh2/` is capped at `10,744 LOC`. Every shared M5 capability must delete obsolete manual layout/placement glue in `titles/fh2/` and tighten `config/parity-guardrails.json`.
4. **Hard C++20 & Monolith Zero-Growth (`AGENTS.md` §§1–2):** Never add `+1` line to any baselined monolith (`libs/fh1data/include/fh1data/ui_scene.h` `408`, `libs/fh1data/src/ui_scene.cpp` `1298`, `libs/ui/src/anark_runtime.cpp` `851`, `apps/carview/hud_scene.cpp` `1041`, `apps/carview/ui.cpp` `2254`, `apps/carview/ui4_chrome.cpp` `2237`, `apps/carview/ui_widgets.cpp` `1587`, `tests/ui4_parity_tests.cpp` `3361`, `tests/scene_screen_tests.cpp` `2324`, `tests/multi_game_ui4_tests.cpp` `889`). Build new M5 subsystems as focused `<750 LOC` `.cpp` / `<400 LOC` `.h` translation units under `libs/ui/`, `apps/carview/ui/`, `apps/carview/render/`, and new `<800 LOC` test files under `tests/`.
5. **Clean-Room & Honest Parity Reporting (`AGENTS.md` §7, `Q018`, `Q020`):** Never paste decompiler output, guest symbols, or retail bytes into engine sources or docs. Never add fake sleep timers, synthetic sine-wave UI audio, or slice-overfitted branches. Strict parity remains governed by `config/parity-guardrails.json` (`MS-SSIM >= 0.75`, `ΔE00 <= 10.0`, `LUFS <= 3.0 dB`, `env_corr >= 0.70`, `oct <= 6.0 dB`).

---

## 2. Verified Pre-Work Audit & Quantified Gap Matrix

### 2.1 Mounted Retail Corpus Census (FH2 vs. FH1)

Direct inspection of `.local/truth/fh2/assets` (ISO+TU2 resolved winners) and `.local/truth/fh1/assets`:

| Asset / Feature Metric | FH2 Corpus | FH1 Corpus | Engineering Implication |
| --- | ---: | ---: | --- |
| Unique UI4 scene stems | **279** (`30` `Anth_*` + `249` shared/numbered) | **37** | Shared engine must handle all `108_*`, `527_*`, `707_*`, `921_*`, `925_*`, `926_*`, `947_*`, `h_*`, `Anth_*` conventions via data, not name tables |
| `.bsg` files & format version | **254** — 100% `FGBkranA` v`(2, 2)` | **37** — 100% `FGBkranA` v`(2, 2)` | One shared `.bsg` parser |
| `.bgf` files & format version | **285** — 100% `AnarkBGF` v`(3, 0)` | **39** — 100% `AnarkBGF` v`(3, 0)` | One shared `.bgf` graph/curve/action parser |
| `.fbf` files & format versions | **262** (`v1006`: 6, `v1007`: 81, `v1008`: 175) | **37** (`v1008`: 37) | Parser must support all three `.fbf` versions (`1006..1008`) without heuristic byte scans |
| Screen registry & pack manifests | `gamemodes/ui_show_screens.xml` (70 KB), `ui4/ResPack.xml` (20 KB) | `ui4/ResPack.xml` | Data-driven screen/resource-pack loading (`CUI4ResourcePackage` contract) |
| Most common `.bgf` slide names | `HIDDEN` (3,502), `FOCUS` (3,258), `SHOWN` (3,235), `BLUR` (3,106), `HIDE` (2,075), `SHOW` (2,005), `DISABLED` (1,977), `SELECT` (1,559), `INTRO` (325), `HIGHLIGHT` (286), `OUTRO` (236), `LOCKED` (229), `UNLOCKED` (175), `Default` (175), `Active` (78), `UNHIGHLIGHT` (50), `Idle` (13) | Identical state vocabulary | State machine & transition director must natively drive full enter/hold/exit slide lifecycles |
| Most common `.bgf` contracts | `SUPER_STACKER` (**2,303**), `PROGRESS_BAR` (375), `SPINNER` (123), `PAUSE_MENU_BUTTON` (95), `SCROLL_BAR` (64), `SLIDER` (45), `LIST` (24), `SUPER_STACKER_LINKAGE` (20), `HUD_COMBINED_NOTIFICATION` (2) | Same contract vocabulary | Live contract execution eliminates manual pixel layout across virtually every menu |
| Embedded Lua behavior references | `EventFire.lua` (37), `DataBoundText.lua` (2), `Localizable.lua` (1), `Behavior.lua` (1) | Same small set | Native C++ implementations of the 4 standard Anark behaviors cover 100% of corpus without a full Lua VM |

### 2.2 TU2 Anark 4.0.7 Runtime Reference Anchors

Verified in `.local/truth/fh2/index.sqlite3` (to be traced cleanly via `tools/re/fh2_index.py` / Ghidra TU2 during implementation; never emit guest symbols in engine C++):

| Subsystem | TU2 Reference Address(es) | Behavioral Contract to Verify |
| --- | --- | --- |
| `AKBGFDeserializer` | `0x8300C5D0`, `0x83010268`, `0x83012A98`, `0x83013910` | Exact `.bgf` wrapper payload, companion table between actions and slides, curve types, enter/exit lists |
| `CAnark4SceneResource::PreProcess` & Scene Resources | `0x82FFFE60`, `0x82FF6950` | Exact `.fbf` v1006–v1008 chunk decode (`kLayer`, `kMaterial`, `kGeometry`, `kText`, `kLight`, `kExtended11`) & `.bsg` transform application |
| `CUI4ResourcePackage::LoadResources` & `CUI4ResourceManager` | `0x82FF0540`, `0x82FFCDD8`, `0x82FFE2B0` | `ResPack.xml` global vs. scene-scoped package load/unload lifecycle and texture resolution precedence |
| Slide Enter/Exit & Command Dispatch | `0x83015F08`, `0x832CC308`, `0x832D4EB8`, `0x832D5380`, `0x832D5830`, `0x832D8080` | `Frame:SlideEnterList` / `Frame:SlideExitList`, `GOTOSLIDE`, `BACKSLIDE`, `GOTONEXTSLIDE`, `GOTOPREVIOUSSLIDE`, child auto-enter |
| `ui4audio` Event Dispatch | `0x8300AC80`, `0x8300BB78` | Mapping `.bgf` audio actions/slide events to real FMOD `.fev`/`.fsb` UI cues (`0` synthetic oscillator SFX) |
| Transition Timing Constants | `0x82815848`, `0x82876720` | `FLOAT_SECONDS_PER_TRANSITION` & `FLOAT_MIN_SECONDS_PER_SLIDE` exact defaults and screen-swap sequencing |

### 2.3 Six Confirmed Structural Gaps in Current `shift-engine`

| # | Gap Area | Current Code Reality | Player-Visible Impact |
| --- | --- | --- | --- |
| **G1** | **Split, Half-Wired UI4 Runtimes** | Live FH1 & FH2 screens use legacy 2D `SceneDraw` / `SceneTimeline` / `SceneScreen` (`apps/carview/{hud_scene,scene_timeline,scene_screen}.cpp` — Z-rot only, `apply_pivot=false`, stateless per-frame rebuilds). FH2 has only **4** `SceneTimeline`/`drive_slide` calls across `titles/fh2/` (2 hard-snapping to `dt=2.0f`/`end_ms`) and relies on manual pixel hacks (e.g. `dy = -245.0f` in `fh2_retail_career_scenes.cpp:129`). Meanwhile, `libs/ui/src/anark_runtime.cpp` + `apps/carview/ui/{ui4_scene_emitter,ui4_scene_host,ui4_overlay_screens}.cpp` implement 4×4 perspective, polygons, clip push/pop, and `SuperStacker`, but lack `kStartTime`/`kEndTime`/`kTimeOffset` active windows and child auto-enter; `Ui4GpuBridge` strips 3D perspective quads back to 2D AABBs (`detect_quad_geom`), drops `kPolygon` vertices, ignores `uv_scale`/`uv_offset` on unmasked quads, and drops `UiBlendMode::kMultiply`; `DigitalGaugeRttHost::update_rtt()` ignores `last_cmds_` and CPU-draws a synthetic gauge; `ui4_overlay_screens.cpp` discards `last_cmds_` for Title/Loading/Controls; FM3 & FM4 bypass UI4 entirely (`screens/shell_render_*.cpp`, 307 primitives, 0 UI4 refs). | Menus appear static, misaligned, or dead; zero retail slide-in/out transitions; FM3/FM4 render synthetic fallback boxes instead of real UI4. |
| **G2** | **2D-Only Vulkan UI Pass & Atlas Hazard** | `apps/carview/renderer_ui.cpp` + `shaders/ui.{vert,frag}` only draw axis-aligned 2D instanced quads (`ui::Instance`, 96 B, 6 kinds). Zero projected 4-corner perspective quads or arbitrary indexed UI meshes. Single fullscreen `vkCmdSetScissor` for the entire pass; depth/stencil disabled (forcing FH1 & FH2 `947_HUD` to hide real tach sweep sprites and draw 8–9 stacked `l.arc()` rings). Single premultiplied alpha pipeline (`kAdditive` emulated via `a=0`; `kMultiply`/`kSubtract`/`kScreen` and 3-texture combiners unsupported). No GPU offscreen UI4 RTT pass. `ui4_atlas.cpp` bump-allocates into `ui.cpp`'s `(2048..4096, 2048..4096)` LRU quadrant and wipes on overflow without 4-frame in-flight GPU protection. | Skewed/angled ForzaTech cards flatten into 2D boxes; clipped scroll lists & radial gauges break or require hardcoded primitives; multiply/screen VFX & glass blur are wrong; atlas wipes risk GPU use-after-free/corruption. |
| **G3** | **Incomplete `.fbf`/`.bsg`/`.bgf` Binary Parsing** | `libs/fh1data/src/ui_scene.cpp` skips `.fbf` `kLayer` (24 B), `kLight` (104 B), 76 B + 8 B of `kMaterial` (blend src/dst, multiply/subtract/screen, multi-texture combiners), `kText` 34 B `text_effect_tail` (outline/glow/bevel), `kExtended11` (heuristic byte-scan), and real `UiGeometry` vertex UVs / Z / vertex colors / index buffers (`extra_offset`). `.bsg` discards 2 `u32` fields per node (+8, +88) and pool flag byte, and `apply_ui_bgf_node_transforms` is unused. `.bgf` skips the 5 B wrapper payload and companion table between actions & slides (`ui_scene.cpp:881–883`), and omits 3D/UV/string curves, enter/exit action lists, and `ui4audio` triggers. | Missing text outlines/glows, wrong blend modes, collapsed/distorted custom UI meshes, missing camera/layer depth, silent slide actions, and missing UV-scroll / 3D card flip animations. |
| **G4** | **Built `libs/ui` Modules Have Zero Runtime Callers** | `SuperStacker` & `SuperStackerLinkage` (`libs/ui/src/anark_runtime.cpp`, plus `SuperStackerCtrl` in `scene_screen.cpp`), `AspectLayout` (`libs/ui/src/aspect_layout.cpp`), `BackdropBlurProfile` & `HdrUiCalibration` (`libs/ui/src/backdrop_calibration.cpp`), `parse_rich_str_markup` / `wrap_rich_text` / `BitmapFontTable` (`libs/ui/src/text_markup.cpp`), and `ContractRegistry` all have **0 live runtime call sites** in `carview`. | 2,303 retail `SUPER_STACKER` menus cannot lay themselves out; rich inline button glyphs/colors fail; non-16:9 framing & HDR UI calibration remain inconsistent across screens. |
| **G5** | **No Persistent Scene Lifecycle or Cross-Scene Transition Director** | Screens instantiate transient stateless `SceneScreen` helpers each frame rather than owning persistent `AnarkUiRuntime` instances managed by a scene stack. No `OUTRO` -> screen swap -> `INTRO` handoff, no modal overlay stack (pause/dialog/toast/loading over live HUD), and no deterministic pause/resume of background scene clocks. | Snappy cuts instead of retail fade/slide/skew transitions; overlapping toasts/HUD elements; inconsistent focus memory when returning from sub-menus. |
| **G6** | **Live Audio & Timing Alignment on UI Transitions** | UI4 `.bgf` audio events (`ui4audio`) are not wired to `SfxEngine`, and loading/transition timing (`FLOAT_SECONDS_PER_TRANSITION`, `slice2` loading frame timing gap noted in M4.7) is driven by ad-hoc timers rather than Anark slide completion and retail resource-pack readiness. | Silent or mismatched UI navigation clicks/whooshes; live-slice transition drift relative to Lavender. |

---

## 3. Target Unified Multi-Game UI4 Architecture

All four layers below are strictly **title-agnostic** in Layers 1–3 (`Q015`), enabling FM3, FM4, FH1, FH2, and future Anark UI4 titles to plug in exclusively through Layer 4 thin adapters.

```text
┌────────────────────────────────────────────────────────────────────────────┐
│ Layer 4: Thin Title ViewModel Adapters (games/<t>/, apps/carview/titles/)  │
│  FH2 | FH1 | FM3 | FM4 | Future Anark 4.0.7 Titles                         │
│  - Binds gameplay state -> ViewModel properties & DataBoundText keys       │
│  - Maps controller/KB actions -> Director commands (Focus, Select, Back)   │
│  - ZERO pixel offsets, ZERO draw_quad/arc hacks, ZERO scene-graph forks    │
└────────────────────────────────────┬───────────────────────────────────────┘
                                     ▼
┌────────────────────────────────────────────────────────────────────────────┐
│ Layer 2: Unified Anark 4.0.7 Runtime, Contracts & Scene Director (libs/ui) │
│  - Ui4SceneDirector: persistent screen stack, modal layers, INTRO->ACTIVE  │
│    ->OUTRO handoffs, focus memory, deterministic dt & ResPack lifecycle    │
│  - Unified AnarkSceneInstance (replaces legacy SceneTimeline+SceneScreen): │
│    * Full 4x4 hierarchy, kStartTime/kEndTime/kTimeOffset active windows    │
│    * SlideEnterList / SlideExitList, GOTOSLIDE/BACK/NEXT/PREV, auto-enter  │
│    * 3D/UV/Color/String/Visibility curves + Bezier/Hermite/Step easing     │
│  - Live Contract Engine: SUPER_STACKER, SUPER_STACKER_LINKAGE, LIST,       │
│    PROGRESS_BAR, SPINNER, SLIDER, SCROLL_BAR, PAUSE_MENU_BUTTON,           │
│    HUD_COMBINED_NOTIFICATION + EventFire/DataBoundText/Localizable         │
│  - Presentation Core: AspectLayout (16:9 safe + edge-to-edge bleed),       │
│    text_markup + PromptGlyphMapper, BackdropBlurProfile + HdrUiCalibration │
│  - Ui4AudioEventSink -> shared SfxEngine FMOD .fev/.fsb cue dispatch       │
└────────────────────────────────────┬───────────────────────────────────────┘
                                     ▼
┌────────────────────────────────────────────────────────────────────────────┐
│ Layer 1: Complete ForzaTech Anark 4.0.7 Asset Model & Parsers              │
│  (libs/ui/src/anark_fbf_v4.cpp, anark_bgf_v4.cpp, anark_bsg_v4.cpp,        │
│   respack_loader.cpp — extending read-only views without growing monolith) │
│  - .fbf v1006/v1007/v1008: kLayer, kCamera, kLight, full kMaterial         │
│    (blend ops, 3-tex combiners, UV transforms), full kGeometry (3D pos,    │
│    UV0/UV1, vertex color, index buffer), full kText (outline/glow/bevel)   │
│  - .bsg v(2,2): full node flags, pool metadata, bind transforms            │
│  - .bgf v(3,0): wrapper header, companion table, action/audio graphs       │
│  - ResPack.xml + ui_show_screens.xml declarative registries                │
└────────────────────────────────────┬───────────────────────────────────────┘
                                     ▼
┌────────────────────────────────────────────────────────────────────────────┐
│ Layer 3: Shared Vulkan UI4 Renderer (apps/carview/render & apps/carview/ui)│
│  - Unified Ui4DrawList -> GPU Command Stream (no lossy 2D AABB collapse):  │
│    * Perspective 4-corner quad & arbitrary indexed UI mesh pipeline        │
│    * Hardware per-batch vkCmdSetScissor + 8-bit stencil clip/mask stack    │
│    * True GPU blend pipelines: Alpha, Premul, Additive, Multiply,          │
│      Subtract, Screen + 3-texture mask/detail/tint combiner shader         │
│    * Text effect shader (SDF/bitmap outline, drop shadow, glow, bevel)     │
│    * Offscreen UI4 RTT pass (FM3/FM4 DigitalGauges, nested group opacity,  │
│      per-panel blurred glass using BackdropBlurProfile)                    │
│  - Frame-Safe Dedicated UI4 Texture Pool / Atlas Manager:                  │
│    * Isolated from ui.cpp's legacy LRU quadrant; 4-frame fence retirement  │
│    * Zero mid-frame wipes, zero VK_LAYER_VALIDATE_SYNC hazards             │
└────────────────────────────────────────────────────────────────────────────┘
```

### 3.1 Layer 1 — Complete Anark 4.0.7 Binary Parser & Model Contract

Because `libs/fh1data/include/fh1data/ui_scene.h` (`408 LOC`) and `libs/fh1data/src/ui_scene.cpp` (`1,298 LOC`) are strictly baselined at zero growth, all new rich v4 scene structures and decoders MUST live in new `<750 LOC` / `<400 LOC` files under `libs/ui/`:

- `libs/ui/include/shift/ui/anark_scene_v4.h` (`<= 400 LOC`) — Canonical, title-agnostic Anark 4.0.7 IR (`AnarkLayer`, `AnarkMaterial`, `AnarkMesh`, `AnarkTextStyle`, `AnarkCurve`, `AnarkAction`, `AnarkSlide`, `AnarkSceneAsset`).
- `libs/ui/src/anark_fbf_parser.cpp` (`<= 750 LOC`) — Complete `.fbf` v1006/v1007/v1008 parser verified against `CAnark4SceneResource::PreProcess` (`0x82FFFE60`):
  - Decodes `kLayer` (24 B: camera index, depth/clear flags, viewport rect, sort mode).
  - Decodes full `kMaterial` (eliminating the skipped 76 B + 8 B payload: explicit src/dst blend factors, blend op, cull mode, depth test/write, up to 3 texture slots with per-slot UV transform/wrap/combiner op, diffuse/emissive/specular color).
  - Decodes full `kGeometry` (`extra_offset` vertex streams: XYZ positions, UV0/UV1, vertex RGBA, triangle index buffers — preserving radial arcs, skewed banners, and curved HUD gauges intact).
  - Decodes `kText` 34 B `text_effect_tail` (stroke/outline color & width, drop shadow offset/color, outer glow, bevel, kerning/tracking, alignment) and replaces the `kExtended11` heuristic scan with exact version-tagged field parsing.
- `libs/ui/src/anark_bgf_parser.cpp` (`<= 750 LOC`) — Complete `.bgf` v`(3, 0)` parser verified against `AKBGFDeserializer` (`0x8300C5D0`, `0x83010268`, `0x83012A98`, `0x83013910`):
  - Decodes the 5 B wrapper payload and companion table between actions and slides.
  - Parses all curve value types (scalar, Vec2/Vec3/Vec4, RGBA, UV offset/scale/rot, string/asset swap, discrete boolean/enum) and interpolation modes (step, linear, Hermite/Bezier tangents).
  - Parses `SlideEnterList`, `SlideExitList`, slide completion actions, `COMMAND_GOTOSLIDE*` / `BACKSLIDE` / `GOTONEXTSLIDE` / `GOTOPREVIOUSSLIDE`, `ui4audio` cues, and behavior attachments (`EventFire`, `DataBoundText`, `Localizable`).
- `libs/ui/src/anark_bsg_parser.cpp` (`<= 400 LOC`) — Complete `.bsg` v`(2, 2)` parser decoding the previously skipped `+8` and `+88` `u32` fields, pool flags, and binding transforms, unifying `apply_ui_bgf_node_transforms` unconditionally.
- `libs/ui/src/respack_registry.cpp` (`<= 400 LOC`) — Parses `ui4/ResPack.xml` and `gamemodes/ui_show_screens.xml` matching `CUI4ResourcePackage::LoadResources` (`0x82FF0540`) and `CUI4ResourceManager` (`0x82FFCDD8` / `0x82FFE2B0`), resolving global vs. screen-scoped texture/font/scene dependencies cleanly via VFS.

### 3.2 Layer 2 — Unified Runtime, Contracts & Scene Transition Director

All new runtime systems live in focused `<750 LOC` files under `libs/ui/` (leaving baselined `libs/ui/src/anark_runtime.cpp` untouched or shrinking it as legacy duplication is retired):

- **Unified Evaluation Engine (`libs/ui/src/anark_evaluator.cpp`, `libs/ui/src/anark_timeline_v4.cpp`):**
  - Merges the strengths of `SceneTimeline` and `AnarkUiRuntime` into one authoritative evaluator:
    - Enforces `kStartTime`, `kEndTime`, and `kTimeOffset` active visibility/playback windows on every node and sub-component.
    - Evaluates full 4×4 hierarchical model-view-projection transforms (respecting node pivot, 3D X/Y/Z Euler/quat rotations, camera FoV/near/far, and `kLayer` orthographic vs. perspective projection).
    - Executes `SlideEnterList` and `SlideExitList` deterministically on every slide transition, including child-component auto-enter (`INTRO`/`SHOW`/`Default`) and slide-end auto-transitions (`INTRO -> SHOWN`, `OUTRO -> HIDDEN`, `SELECT -> FOCUS`).
    - Emits structured `Ui4AudioCue` events (`cue_name`, `bank_hint`, `node_id`) on slide enter/exit/action triggers matching TU2 `ui4audio` (`0x8300AC80` / `0x8300BB78`).
- **Live Contract & Behavior Engine (`libs/ui/src/anark_contracts.cpp`, `libs/ui/src/anark_behaviors.cpp`):**
  - Wires all 9 retail contracts directly into scene evaluation (eliminating manual pixel layout across 2,303+ FH2 widgets):
    1. `SUPER_STACKER` & `SUPER_STACKER_LINKAGE` (2,323 instances): dynamic item instantiation/pooling, axis spacing, wrap/scroll viewport clipping, focus-driven slide states (`FOCUS`/`BLUR`/`DISABLED`/`LOCKED`/`SELECT`), and linked master-detail panels.
    2. `PROGRESS_BAR` (375): continuous fill via clip rect, UV crop, or timeline scrub (`0..1`).
    3. `SPINNER` (123): left/right cycling option widget with disabled arrow states.
    4. `PAUSE_MENU_BUTTON` (95): standardized button focus/select/icon/label binding.
    5. `SCROLL_BAR` (64) & `SLIDER` (45): proportional thumb position/length and step-value scrub.
    6. `LIST` (24): vertical/horizontal list with scrollbar sync and wrap navigation.
    7. `HUD_COMBINED_NOTIFICATION` (2): queued toast/award stack with `INTRO -> SHOWN -> OUTRO` lifetime.
  - Native C++ implementations of `EventFire`, `DataBoundText` (wired to `text_markup.cpp` + `PromptGlyphMapper` for inline controller glyphs, localized strings, and color tags), and `Localizable`.
- **Persistent Scene Director & Transition Stack (`libs/ui/include/shift/ui/ui4_director.h`, `libs/ui/src/ui4_director.cpp`):**
  - Manages layered persistent `AnarkSceneInstance` ownership (`kWorldHud`, `kScreenBase`, `kModalOverlay`, `kToastLayer`, `kLoadingCurtain`, `kSystemPrompt`).
  - Orchestrates retail screen transitions using TU2 `FLOAT_SECONDS_PER_TRANSITION` (`0x82815848`) and `FLOAT_MIN_SECONDS_PER_SLIDE` (`0x82876720`):
    - Screen A plays `OUTRO` -> on `OUTRO` completion (or cross-fade overlap point), Screen B enters `INTRO` -> settles into `SHOWN`/`FOCUS` with focus memory preserved on stack pop.
    - Never blocks the main render thread while loading next screen's `ResPack` textures; animates loading/curtain scenes smoothly at full refresh rate (`60 Hz` / `144 Hz`).
  - Integrates `AspectLayout` (`libs/ui/src/aspect_layout.cpp`) universally:
    - 16:9 authored safe-frame (`1280x720`) scales cleanly into arbitrary aspect ratios (`16:9`, `16:10`, `1.854:1`, `21:9`, `32:9`), while full-bleed backdrop/dim/letterbox layers expand edge-to-edge automatically (permanently eliminating non-16:9 backdrop gaps).
  - Integrates `BackdropBlurProfile` & `HdrUiCalibration` (`libs/ui/src/backdrop_calibration.cpp`) so every menu backdrop uses calibrated blur/vignette/HDR paper-white nits rather than hardcoded dark alpha rectangles.

### 3.3 Layer 3 — Shared Vulkan UI4 Renderer (`apps/carview/render` & `apps/carview/ui`)

All GPU renderer additions must be placed in new `<750 LOC` TUs (`apps/carview/render/ui4_vk_renderer.{h,cpp}`, `apps/carview/render/ui4_rtt_pass.{h,cpp}`, `apps/carview/ui/ui4_texture_pool.{h,cpp}`, `apps/carview/ui/ui4_draw_compiler.{h,cpp}`) and new shaders (`apps/carview/shaders/ui4_mesh.{vert,frag}` + compiled `.spv` / `.wgsl` + updated `shader_manifest.json`), keeping `apps/carview/renderer_ui.cpp` and `apps/carview/ui.cpp` within baseline ceilings:

1. **Perspective 4-Corner Quad & Indexed UI Mesh Pipeline (`ui4_mesh.vert` / `ui4_mesh.frag`):**
   - Vertex layout: `vec4 clip_pos` (pre-projected or MVP-transformed with real `w` for perspective-correct UV interpolation), `vec2 uv0`, `vec2 uv1`, `vec4 color` (linear premul/straight RGBA), `uint flags_and_combiner`.
   - Renders both perspective-tilted Anark cards (3D card flips, skewed ForzaTech tiles, angled HUD) and arbitrary indexed `.fbf` meshes (curved tach sweeps, radial progress arcs, custom masks) with zero 2D AABB degradation.
2. **Hardware Scissor & 8-Bit Stencil Masking Stack:**
   - Emits per-batch `vkCmdSetScissor` for rectangular clip pushes (`SUPER_STACKER` scroll windows, `PROGRESS_BAR` crops).
   - Allocates a lightweight `VK_FORMAT_S8_UINT` (or `D24S8` / `D32S8` fallback queried cleanly from physical device properties) UI4 stencil attachment for arbitrary mesh/alpha-test clip masks (`CLIP_PUSH_MASK` increments stencil ref, child draws test `EQUAL`, `CLIP_POP_MASK` decrements).
   - Unlocks real retail tach/speedo sweep sprites in FH1 & FH2 `947_HUD` (retiring the 8–9 stacked `l.arc()` workaround).
3. **Full Anark Blend Modes & 3-Texture Combiner:**
   - Dedicated Vulkan pipeline variants sharing one pipeline layout:
     - `kAlpha` (standard src-alpha / 1-src-alpha)
     - `kPremul` (one / 1-src-alpha)
     - `kAdditive` (src-alpha / one)
     - `kMultiply` (dst-color / 1-src-alpha)
     - `kSubtract` (reverse-subtract)
     - `kScreen` (one / 1-src-color)
   - Fragment shader supports up to 3 bound texture slots (`albedo`, `mask/alpha`, `detail/gradient`) with per-slot UV transform (`scale`, `offset`, `rot`) and combiner mode, plus SDF/bitmap text effects (outline, shadow, outer glow) from `.fbf` `kText` `text_effect_tail`.
4. **Offscreen UI4 Render-to-Texture (RTT) Pass (`ui4_rtt_pass.cpp`):**
   - Renders isolated UI4 sub-scenes or opacity groups into pooled offscreen `R8G8B8A8_UNORM` / `R16G16B16A16_SFLOAT` targets with proper Vulkan synchronization barriers (`VK_LAYER_VALIDATE_SYNC=1` clean):
     - Powers real GPU-rendered **FM3/FM4 `DigitalGauges`** (retiring the CPU-drawn synthetic fallback in `DigitalGaugeRttHost::update_rtt()`).
     - Powers true **nested group opacity** (compositing an entire fading panel once instead of double-blending overlapping child layers).
     - Powers **per-panel blurred glass** backdrops driven by `BackdropBlurProfile` (downsampled Kawase/dual-filter scene blur sampled cleanly behind UI4 panels).
5. **Frame-Safe Dedicated UI4 Texture Pool & Atlas (`ui4_texture_pool.cpp`):**
   - Completely decouples UI4 textures from `ui.cpp`'s legacy `(2048..4096, 2048..4096)` scratch quadrant (eliminating the `ui4_atlas.cpp` collision and mid-frame wipe hazard).
   - Dedicated paged atlas / bindless texture array with `SHIFT_FRAMES_IN_FLIGHT + 2` (4-frame) deferred retirement queue before any slot or `VkImage` is recycled.
   - Supports async staging + mipmapped BC1/BC3/BC7/RGBA8 upload without blocking the main frame.

### 3.4 Layer 4 — Thin Multi-Game ViewModel Adapters & Legacy Retirement

Once Layers 1–3 are live, each game binds via thin data-driven ViewModels while deleting legacy hacks:

- **FH2 (`apps/carview/titles/fh2/`):**
  - Replace static/hard-snapped/pixel-offset screens in `fh2_retail_career_scenes.cpp`, `fh2_hud_render.cpp`, `fh2_title_screens.cpp`, `fh2_hub_screens.cpp`, and `fh2_screen_render.cpp` with persistent `Ui4SceneDirector` scenes driven by mounted `.bsg`/`.bgf`/`.fbf` + `ui_show_screens.xml` + `ResPack.xml`.
  - Delete obsolete manual `dy = -245.0f` / `place_rect` / hardcoded arc / duplicate prompt workarounds; target a meaningful net LOC reduction below `15,520 LOC` and tighten `config/parity-guardrails.json`.
- **FH1 (`apps/carview/titles/fh1/` + shared screens):**
  - Route FH1's `SceneDraw`/`SceneScreen` callers through the unified Layer 2/3 backend while preserving 100% FH1 corpus & visual compatibility (`fh1_*` tests green).
- **FM3 & FM4 (`apps/carview/screens/` + `apps/carview/ui/`):**
  - Replace `MultiGameShell`'s synthetic `shell_render_*.cpp` fallback boxes, `ui4_overlay_screens.cpp`'s discarded `last_cmds_`, and `DigitalGaugeRttHost`'s synthetic CPU gauge with the unified `Ui4SceneDirector` + `ui4_rtt_pass.cpp` so FM3 & FM4 boot, menus, overlays, and cockpit digital gauges run on real mounted UI4 assets.

---

## 4. Phased Implementation Plan (M5.0 — M5.7)

Execute strictly **one phase at a time**, committing each phase with clean Conventional Commits (zero AI attribution) after passing its fast structural + Vulkan validation gates. Do **not** run the expensive 7-slice live video suite until M5.7 (use fast targeted CTests, mounted corpus tests, and targeted Lavender `fh2_inspect.py` / visual spot checks during M5.0–M5.6).

### Phase M5.0 — TU2 Anark 4.0.7 Contract Trace & Mounted Corpus Audit Harness
- **Data + Decomp First:**
  - Trace TU2 `AKBGFDeserializer` (`0x8300C5D0`, `0x83010268`, `0x83012A98`, `0x83013910`), `CAnark4SceneResource::PreProcess` (`0x82FFFE60`), `CUI4ResourcePackage::LoadResources` (`0x82FF0540`), `Frame:SlideEnterList`/`SlideExitList` (`0x83015F08`), slide commands (`0x832CC308`..`0x832D8080`), `ui4audio` (`0x8300AC80`, `0x8300BB78`), and transition constants (`0x82815848`, `0x82876720`).
  - Record verified contracts as versioned local claims via `tools/re/fh2_claims.py` under ignored `.local/truth/fh2/claims/`.
  - Capture baseline Lavender UI4 runtime inspection snapshots (`tools/re/fh2_inspect.py`) for key FH2 screens (Title/Press Start, First-Run Settings, Loading Curtain, HUD, Starter Picker, Hub/Event Menu, Pause, Post-Race/Podium, Garage/Upgrade, Map Overlay) to ground exact active scene stems, slide names, contract bindings, and audio cues.
- **Deliverable:** `tests/ui4_corpus_audit_tests.cpp` (`<= 800 LOC`) validating zero-error parse invariants across all mounted FH1 (`37`) + FH2 (`279`) + FM3/FM4 (when present) UI4 assets.

### Phase M5.1 — Complete Layer 1 Parsers (`.fbf` v1006–1008, `.bsg`, `.bgf`, `ResPack.xml`, `ui_show_screens.xml`)
- **Files:** New `libs/ui/include/shift/ui/anark_scene_v4.h`, `libs/ui/src/{anark_fbf_parser,anark_bgf_parser,anark_bsg_parser,respack_registry}.cpp`, `tests/ui4_parser_v4_tests.cpp`.
- **Scope:**
  - Decode every skipped `.fbf` chunk (`kLayer`, `kLight`, full `kMaterial`, full `kGeometry` vertex/index streams, `kText` `text_effect_tail`, exact `kExtended11` across v1006/1007/1008).
  - Decode `.bsg` node flags/metadata and `.bgf` wrapper header, companion table, all curve types, enter/exit lists, slide commands, and `ui4audio` triggers.
  - Decode `ui4/ResPack.xml` and `gamemodes/ui_show_screens.xml`.
- **Gate:** `ui4_parser_v4_tests` passes (both unit tests on synthetic edge cases and mounted corpus test parsing **279/279 FH2 + 37/37 FH1** scenes with 0 unknown/skipped structural chunks and 0 heuristic byte-scans).

### Phase M5.2 — Layer 2 Unified Runtime, Contracts, Text Markup, Aspect & `ui4audio`
- **Files:** New `libs/ui/include/shift/ui/{anark_evaluator,anark_contracts,ui4_director}.h`, `libs/ui/src/{anark_evaluator,anark_timeline_v4,anark_contracts,anark_behaviors,ui4_director}.cpp`, `tests/ui4_director_tests.cpp`.
- **Scope:**
  - Unify 4×4 hierarchical transforms, `kStartTime`/`kEndTime`/`kTimeOffset` active windows, `SlideEnterList`/`SlideExitList`, child auto-enter, and all `.bgf` curve types.
  - Wire live `SUPER_STACKER`, `SUPER_STACKER_LINKAGE`, `PROGRESS_BAR`, `SPINNER`, `PAUSE_MENU_BUTTON`, `SCROLL_BAR`, `SLIDER`, `LIST`, `HUD_COMBINED_NOTIFICATION`, and native `EventFire`/`DataBoundText`/`Localizable`.
  - Wire `libs/ui/src/{aspect_layout,backdrop_calibration,text_markup,prompt_glyphs}.cpp` into the live runtime pipeline (eliminating 0-call-site dead code).
  - Implement `Ui4SceneDirector` persistent screen stack (`INTRO -> ACTIVE/FOCUS -> OUTRO -> swap`) using TU2 transition timings and emit `Ui4AudioCue` events to `SfxEngine` (real FMOD `.fev`/`.fsb` cues only; zero sine oscillators).
- **Gate:** `ui4_director_tests` passes (verifying deterministic slide sequences, `SUPER_STACKER` focus/scroll layout, rich markup glyph wrapping, `16:9` / `1.854:1` / `21:9` aspect framing, and audio cue emission).

### Phase M5.3 — Layer 3 Shared Vulkan UI4 Renderer, Stencil Clipping, Blend Modes, RTT & Frame-Safe Texture Pool
- **Files:** New `apps/carview/render/ui4_vk_renderer.{h,cpp}`, `apps/carview/render/ui4_rtt_pass.{h,cpp}`, `apps/carview/ui/ui4_texture_pool.{h,cpp}`, `apps/carview/ui/ui4_draw_compiler.{h,cpp}`, `apps/carview/shaders/ui4_mesh.{vert,frag}` (+ compiled `.spv`, `.wgsl`, `shader_manifest.json`), `tests/ui4_vulkan_pass_tests.cpp`.
- **Scope:**
  - Implement perspective 4-corner quad + indexed mesh pipeline, hardware per-batch `vkCmdSetScissor`, 8-bit stencil clip/mask push-pop, all 6 blend pipelines (`Alpha`, `Premul`, `Additive`, `Multiply`, `Subtract`, `Screen`), 3-texture combiners, and `.fbf` text effects (outline/glow/shadow).
  - Implement offscreen GPU RTT pass (nested group opacity, Kawase glass blur via `BackdropBlurProfile`, and real GPU `DigitalGauges`).
  - Replace `ui4_atlas.cpp`'s unsafe bump-allocator into `ui.cpp`'s quadrant with frame-safe `Ui4TexturePool` (4-frame deferred GPU retirement).
- **Gate:** `ui4_vulkan_pass_tests` + full non-corpus CTest suite passes with **`VK_LAYER_KHRONOS_validation` + `VK_LAYER_VALIDATE_SYNC=1` = 0 errors, 0 warnings**; headless golden render tests verify perspective quad, stencil mask, multiply/additive/screen blends, text outline, and RTT output.

### Phase M5.4 — FH2 Core Flow, Boot, Title, Loading, HUD & Pause Migration (Retire Legacy Glue)
- **Scope:**
  - Migrate FH2's core screens onto `Ui4SceneDirector` + Layer 3 renderer:
    - Boot / Press Start / First-Run Settings (`slice0`/`slice1` UI4 overlays & prompts — zero duplicate prompts, real retail intro/outro transitions).
    - Loading Curtains & Resource-Pack transitions (smooth animated spinners/backgrounds matching TU2 transition timing, directly targeting `slice2` loading timing drift).
    - Live Driving HUD (`947_HUD` — real stenciled/mesh tach sweep sprites replacing stacked `l.arc()` fallbacks, animated RPM/gear/speed/skill-chain/minimap/GPS/race standings/combined notifications).
    - Pause Menu & Modal Dialogs (`PAUSE_MENU_BUTTON`, `SUPER_STACKER` navigation with real `FOCUS`/`BLUR`/`SELECT` animations and FMOD UI audio).
  - Delete replaced bespoke FH2 draw/offset glue in `apps/carview/titles/fh2/` (`Q019` net LOC decrease).
- **Gate:** Focused FH2 UI4 CTests + `check-code-quality.py --ci --verify-baseline origin/main` + targeted Lavender `fh2_inspect.py` scene/slide/audio comparison.

### Phase M5.5 — FH2 Career, Starter Picker, Hub, Event Roster, Garage, Upgrades, Map & Post-Race Migration
- **Scope:**
  - Migrate all remaining FH2 interactive screens onto real retail `.bsg`/`.bgf`/`.fbf` scenes via `Ui4SceneDirector` + `SUPER_STACKER` + `AspectLayout`:
    - Starter Car Picker (real animated car strip, manufacturer emblem/flag/PI badge from `Data_Car` + `ResPack`, async car-swap staging without blocking UI animations).
    - Festival Hub Landing, Championship/Event Roster, Division Picker, Road Trip Map & Destination Select, Showcase Intro/Outro, Perks, Barn Finds, Bucket List.
    - Garage, Autoshow, Auto-Upgrade / Upgrade Shop, and Post-Race Podium / Credits / XP / Wristband / Affinity / Sponsorship reward sequence (real retail awards UI4 sequence with `INTRO -> SHOWN -> OUTRO` animations and FMOD stingers).
    - Replay (`F7`) HUD bar and non-16:9 edge-to-edge backdrop framing verified at `1280x720`, `1920x1035` (`1.854:1`), and `2560x1080` (`21:9`).
  - Delete obsolete manual `dy`/`place_rect`/fallback screen code in `apps/carview/titles/fh2/` and tighten `config/parity-guardrails.json`.
- **Gate:** Focused FH2 career UI4 & aspect-ratio tests + `fh2_m4_soak_tests` + `VK_LAYER_VALIDATE_SYNC=1` clean.

### Phase M5.6 — Multi-Game Convergence Verification (FH1, FM3, FM4 & Future-Proofing)
- **Scope:**
  - Route FH1's active UI4 screens cleanly through the unified Layer 2/3 backend (zero regression on FH1 HUD/menus/corpus tests).
  - Wire `ui4_overlay_screens.cpp` (Title/Loading/Controls), `DigitalGaugeRttHost` (real GPU RTT replacing CPU synthetic gauge), and FM3/FM4 shell screens onto `Ui4SceneDirector` so FM3 & FM4 render real mounted UI4 scenes instead of `MultiGameShell`'s 307 synthetic primitives (keeping graceful degraded fallback only when a game directory has no mounted UI4 assets).
  - Retire dead legacy bridge code (`detect_quad_geom` AABB collapse, `ui4_atlas.cpp` unsafe quadrant hack, unused `SceneScreen` duplicates) and run `python tools/check-code-quality.py --tighten`.
- **Gate:** Full mounted multi-title corpus suite (FH1, FH2, FM3, FM4) passes; `Q015` confirms zero title branching in `libs/ui/` and `apps/carview/{ui,render}/`.

### Phase M5.7 — Final M5 Freeze, Full Verification, 5-Axis Visual Audit & Handoff
- **Verification Matrix:**
  1. `python tools/check-clang-format.py --diff origin/main` — 0 diffs.
  2. `python tools/check-code-quality.py --self-test --ci --verify-baseline origin/main` — PASS (with tightened baselines & `config/parity-guardrails.json`).
  3. `python tools/check-provenance.py` — PASS (0 violations).
  4. Full non-corpus CTest suite with `SHIFT_VALIDATION=1` + `VK_LAYER_VALIDATE_SYNC=1` — 100% PASS, 0 Vulkan core/sync validation errors.
  5. All mounted corpus CTests (FH1 + FH2 + FM3 + FM4) — 100% PASS.
  6. All Python tooling suites (`tools/re`, `tools/parity`, `tools/race`) — 100% PASS (report any skipped mounted/MCP checks separately).
  7. 60 Hz deterministic flicker burst (`tools/parity/detect-flicker.py`) with Vulkan + sync validation — PASS.
  8. Freeze `.local/tooling/m5-final-bin/carview.exe` outside `build/`, create `.local/tooling/m5-final-play.ps1` (`-Check` verified, preserving `m1`/`m2`/`m3`/`m35`/`m4` launchers).
  9. Run all 7 live parity timelines (`compare-live-session.py` + `verify-live-runs.py`) pinned to frozen `.local/tooling/m5-final-bin/carview.exe` and `.local/tooling/oracle-career/lavender_shift.exe` into a new private directory `.local/tooling/m5-final-suite` (never overwrite tracked `parity/fh2/scorecard.json` unless intentionally updating verified tracked results).
  10. **Mandatory 5-Axis Visual & Audio Defect Audit** of synchronized `side_by_side.mp4` + checkpoint PNGs across all 5 axes: (1) World/Festival Props & Layers, (2) Car Spawn & Road Trajectory, (3) Lighting/Materials/Car Paint/Flicker, (4) Anark UI4 Layout/Icons/Loading/Transitions, (5) Live Audio Mix & Events.
  11. Update `docs/FH2.md` and `docs/backlog/FH2_EVIDENCE.md` with frozen SHA-256, verified receipts, and honest parity status (`SMOKE_ONLY (PARITY FAIL — GAPS OPEN)` unless `strict_parity_passed == true` under all `Q018` floors).

---

## 5. Non-Negotiable Quality & Anti-Regression Checklist

| Gate | Requirement |
| --- | --- |
| **Zero Monolith Growth** | `ui_scene.h` (`<=408`), `ui_scene.cpp` (`<=1298`), `anark_runtime.cpp` (`<=851`), `hud_scene.cpp` (`<=1041`), `ui.cpp` (`<=2254`), `ui4_chrome.cpp` (`<=2237`), `ui_widgets.cpp` (`<=1587`) never grow by even `+1` line |
| **`Q015` Title-Agnostic Core** | Zero title enums, title strings, or game-specific screen names inside `libs/ui/`, `apps/carview/ui/`, or `apps/carview/render/` |
| **`Q019` FH2 Shrink-Only Ratchet** | `apps/carview/titles/fh2/` (`<=43` files, `forbid_new_files: true`, net LOC `< 15,520`) and `games/fh2/` (`<=10,744 LOC`); tighten `config/parity-guardrails.json` upon completion |
| **`Q020` Zero Shortcuts** | Zero `.xpad.json` / `slice[0-9]` references in engine C++, zero fake `k*LoadSec` sleep timers, zero `sinf` oscillator UI SFX |
| **Vulkan Validation Clean** | `0` validation / sync errors under `VK_LAYER_KHRONOS_validation` + `VK_LAYER_VALIDATE_SYNC=1` across all UI4 pipelines, stencil masks, RTT passes, and texture pool retirements |
| **Shader Parity** | Every new/edited `.vert`/`.frag` under `apps/carview/shaders/` ships rebuilt prebuilt `.spv`, `.wgsl`, and `shader_manifest.json` |
| **Clean-Room Provenance** | `python tools/check-provenance.py` passes with 0 findings |
| **Honest Reporting (`Q018`)** | Report exact `MS-SSIM`, `ΔE00`, `LUFS`, `env_corr`, `oct`, and 5-axis video audit; never claim `"PASS"` or `"1:1 parity"` unless `strict_parity_passed == true` |
