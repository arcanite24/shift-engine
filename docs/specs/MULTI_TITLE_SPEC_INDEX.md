# Shift Engine — Multi-Title Format & Behavior Spec Hub (`RE-01`)

> Unified specification index for **ForzaTech 360** titles (`fh1`, `fh2`, `fm3`, `fm4`) and future racing modules (`xb1-*`, `thirdparty-*`). Every title spec documents **deltas only** relative to the FH1 baseline rather than duplicating prose.

## Format Specifications (`docs/formats/`)

| Spec ID | Document | Titles Covered | Implementing Modules | Verification Gate |
| --- | --- | --- | --- | --- |
| `FORMAT-FORZATECH360-DELTAS` | [FORZATECH360_DELTAS.md](../formats/FORZATECH360_DELTAS.md) | `fh1`, `fh2`, `fm3`, `fm4` | `shift_forzatech360`, `shift_vfs`, `shift_catalog`, `shift_audio` | `multi_game_arch_tests` + `--corpus` |
| `FORMAT-MLP-TRACK-AI` | [MLP_TRACK_AI.md](../formats/MLP_TRACK_AI.md) | `fm3`, `fm4` | `shift_race` (`racing_line_provider.*`), `tools/re/track-ai-inspect.py` | `multi_game_arch_tests` + 305/305 FM3 corpus |
| `FORMAT-UISCENES` | [UI_SCENE_ANIMATION.md](../UI_SCENE_ANIMATION.md), [UI_SCENE_SCREENS.md](../UI_SCENE_SCREENS.md) | `fh1`, `fh2`, `fm3`, `fm4` | `shift_forzatech360` (`ui_scene.*`), `shift_ui`, `tools/re/ui4-census.py` | 728/728 scenes (FH1+FH2+FM3+154 DigitalGauges) |
| `ARCH-CONVERGENCE-M6` | [SHARED_ENGINE_CONVERGENCE_M6.md](SHARED_ENGINE_CONVERGENCE_M6.md) | `fh1`, `fh2`, `fm3`, `fm4` | `libs/*`, `apps/carview/{runtime,render,ui,screens,audio,fmv}` | `check-code-quality --verify-baseline` + `ctest -LE corpus` + multi-title corpus |

## Offline RE Workbench (`tools/re/`)

| Tool | Backlog ID | Purpose |
| --- | --- | --- |
| `tools/re/disc-census-multi.py` | `RE-05` | Folder, direct XISO/XGD3 ISO, and Disc 2 STFS file/ZIP census |
| `tools/re/db-schema-diff.py` | `RE-08` | SQLite `gamedb.slt` table & column schema differ across titles |
| `tools/re/track-ai-inspect.py` | `RE-10` | Turn 10 `MLPDataStart` (`.geo`/`.irt`/`.seg`/`.pit`) parser & SVG exporter |
| `tools/re/ui4-census.py` | `RE-25` | Cross-title Anark UI4 `.bgf`/`.bsg`/`.fbf` + `DigitalGauges` scene/contract/handler census |
| `apps/re-tool` (`shift-re-tool`) | `RE-09` | Zero-extraction XISO/LZX extraction & corpus verifier (`census-carbins`, `census-fev`, `census-ui4`) |
