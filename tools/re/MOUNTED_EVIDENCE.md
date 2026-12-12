# FH2 mounted assets and collision evidence

Run from the Shift root in PowerShell 7 with Python 3.11+ and a configured Windows build. Keep extracted files, reports, profiles and captures under ignored local paths. Use the actual paths for one disc and its matching update.

```powershell
.\tools\fast-build.ps1 -Target shift-re-tool
.\tools\fast-build.ps1 -Target world_collision_filter_tests -Test -TestRegex '^world_collision_filter_tests$'
$tool = $env:SHIFT_RE_TOOL = (Resolve-Path build/apps/re-tool/shift-re-tool.exe).Path
$iso = $env:SHIFT_FH2_ISO = (Get-Item -LiteralPath 'E:/roms/xbox360/Forza Horizon 2 (USA) (En,Ja,Fr,De,Es,It,Pt,Zh,Pl,Ru).iso').FullName
$tu = $env:SHIFT_FH2_TU = (Get-Item -LiteralPath 'E:/roms/xbox360/Forza Horizon 2 (World) (v2) (54FD9324) (Title Update).zip').FullName
```

## Check the winning bytes

```powershell
& $tool explain $iso media/db/gamedb.slt --expect-layer base_disc
& $tool explain $iso media/db/gamedb.slt --tu $tu --expect-layer title_update
& $tool explain $iso media/tracks/Anthem/Ribbon_00/TrackRoute2183.xml --tu $tu --expect-layer title_update
& $tool explain $iso media/gamemodes.zip --tu $tu --member ./barnfinds.xml --expect-layer base_disc
& $tool explain $iso media/gamemodes.zip --tu $tu --member Anthem/barnfinds.xml --expect-layer title_update
& $tool explain $iso media/gamemodes.zip --tu $tu --member Anthem/barnfinds.xml --raw-member
& $tool list-zip $iso media/tracks/anthem/bin.zip --limit 3 --json
```

The native CLI mounts only the disc unless given `--tu`. Python's collision inspector also reads `SHIFT_FH2_TU`. A mounted update can leave an asset on disc. Assert the expected layer when that distinction matters. Keep `winner`, `candidates`, `archive_candidates` when present, size and SHA-256. Unknown options, unreadable mounts and ambiguous basenames fail. A bare `barnfinds.xml` matches two members.

Logical member lookup compares the exact path under the ZIP stem with the physical member, preferring the higher layer and then loose files within a layer. `--raw-member` reads only the winning physical archive. Confirm which lookup the consumer uses. For large archives, list the directory and extract a selected member. Plain `extract --hex 16` bounds the preview. JSON hashing reads the entire selected asset. `extract --out` requires a new path.

On the supplied corpus the DB changes from 4,061,184 to 4,062,208 bytes. Both have 260 tables. Car 2161's bucket changes from 11 to 21, Livery_Decals from 100 to 99 rows, and route 2183 has two changed transforms. Compare rows in the winning DB.

## Check the inventory against the mount

The inventory reads the **extracted** roots in [games.toml](../../parity/games.toml). Coordinate refreshes with anyone publishing an index. The following writes the local manifest and a separate coverage report, preserving existing sidecars.

```powershell
python -B tools/parity/setup-truth.py --game fh2 --inventory-only
if ($LASTEXITCODE) { throw 'Inventory refresh failed' }
python -B tools/parity/audit-coverage.py --game fh2 --out .local/tooling/coverage.json
if ($LASTEXITCODE) { throw 'Coverage audit failed' }
```

For the supplied TU2, this cross-check covers 78 selected winners across XML (24), BGF (6), FBF (8), FEV (20) and FSB (20). It checks each full virtual path, including audio aliases. It does not authenticate the entire ISO or the running executable.

```powershell
$m = Get-Content .local/truth/fh2/manifest.json -Raw | ConvertFrom-Json -AsHashtable
$checked = 0
foreach ($entry in $m.asset_origins.GetEnumerator()) {
    if ($entry.Value.source -notin 'tu_media','update_dir') { continue }
    $result = & $tool explain $iso $entry.Key --tu $tu --expect-layer title_update
    if ($LASTEXITCODE) { throw $entry.Key }
    $r = $result | ConvertFrom-Json
    if ($r.winner.key -cne $entry.Key -or $r.size -ne $entry.Value.bytes -or $r.sha256 -ne $entry.Value.sha256) {
        throw "Inventory mismatch for $($entry.Key)"
    }
    $checked++
}
if ($checked -ne 78) { throw "Unexpected TU2 corpus size $checked" }
```

Inspect `asset_origins` and `shadows` per component. A disc BSG can use a TU BGF and FBF. Check `ui4_summary.unresolved` and `audio_banks.aliases`. Static parser coverage cannot establish runtime reachability or parity. Changed inputs invalidate cached coverage.

The supplied corpus has 1,124 strict XML documents. Five UTF-8 files across credits, radio and UI audio fail strict XML parsing. Their original errors stay in `parse_errors`. [The structural scanner](../parity/fh2_xml.py) records only tag and attribute names in `structure_only` for recognized syntax, including literal ampersands, embedded comment openers, leading digits in `3dPanLevel` and repeated cue attributes. It leaves the bytes intact. These files do not supply parsed values or scene references to the inventory. Inspect `scan_errors` for unresolved documents.

## Investigate a loss of contact

```powershell
python -B tools/re/collision.py index
python -B tools/re/collision.py ground 9600 -6306 --route 243
python -B tools/re/collision.py series .local/a1b/series
```

The inspector reads the COL lattice and selected FIZ tiles through the mount, cross-checking the shared parsers. Anthem has 7,804 indexed tiles. The example point is in tile 1215. X/Z are game metres. A static triangle under the vehicle origin cannot prove wheel contact or live residency. The legacy A1b capture brackets 28 falls across four events. The default AI profile's XML threshold is −50 m. Crossing it alone does not prove a recovery occurred.

For a **new** capture use a dedicated PowerShell session and fresh directory. Set these variables only for the Shift game process, preserving the matching earned save and timeline for separate runs. The race and collision writers truncate their files and the stream writer appends.

```powershell
$run = (New-Item -ItemType Directory -Path ".local/tooling/run-$([guid]::NewGuid())").FullName
$env:SHIFT_RACE_INCIDENTS = Join-Path $run 'ai.csv'
$env:SHIFT_STREAM_TRACE = Join-Path $run 'stream.csv'
$env:SHIFT_COLLISION_TRACE = Join-Path $run 'collision.jsonl'
```

Keep combined game stdout and stderr in `$run/stdout.log` for championship routes. Preserve binary and profile identities alongside the capture. After the game closes, run `python -B tools/re/collision.py series $run`. Use `--trace PATH` for an explicit collision file. The reader checks exact race/slot/QPC stamps, four wheel probes, triangle ownership and per-layer commits. Compare requests and commits separately. A decoded cache eviction can leave a committed mesh resident. Inspect unmatched swaps, missing probes and recovery reasons before drawing conclusions. Legacy CSV clocks cannot establish this join. A Shift trace alone cannot answer what retail did.

## Regression checks

Run in a shell without live trace outputs configured. Mounted tests use the variables above. Set `SHIFT_A1B_SERIES` only for the original historical four-event capture. Set `SHIFT_COLLISION_TEST` if the test executable lives outside `build/tests`.

```powershell
$env:SHIFT_A1B_SERIES = '.local/a1b/series'
python -B -m unittest tools.re.test_mount_assets tools.re.test_collision tools.re.test_collision_trace -v
python -B -m unittest discover -s tools/parity -p test_coverage_inputs.py -v
python -B -m unittest discover -s tools/parity -p test_fh2_xml.py -v
python -B tools/parity/audit-coverage.py --self-test
```
