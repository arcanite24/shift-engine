# FH2 tool reference

Choose work from the [FH2 handoff](../../docs/FH2.md). Consult only the relevant procedures below.

Use the supplied disc and TU2 with Python 3.11+ on Windows. Keep inputs, generated sources, symbols, claims, profiles and captures private under ignored paths. Write new engine behavior independently. Guest probes belong in the sibling Lavender checkout. Its `docs/findings/oracle-race-trace.md` records the measured hooks, unstated assumptions and unobserved paths.

## Select one build

Follow [mounted asset setup](MOUNTED_EVIDENCE.md) to build the reader and set `SHIFT_RE_TOOL`, `SHIFT_FH2_ISO` and `SHIFT_FH2_TU`. The probes require the corresponding Lavender analysis config and trace writer, regeneration and a rebuilt executable. Copy the executable and its support DLLs and WASAPI helper to a dedicated run directory. Freeze the matching native build and its support files too. The following examples use this investigation's private paths. Substitute your own snapshot directories when rebuilding.

```powershell
$env:SHIFT_ORACLE_BIN = (Resolve-Path .local/tooling/oracle-career).Path
$env:SHIFT_CARVIEW = (Resolve-Path .local/tooling/race-bin/carview.exe).Path
$live = @('--oracle-bin-dir', $env:SHIFT_ORACLE_BIN, '--carview', $env:SHIFT_CARVIEW)
$generated = (Resolve-Path ../lavender-shift/.local/generated/default).Path
$run = ".local/investigations/$([guid]::NewGuid().ToString('N'))"
New-Item -ItemType Directory -Path $run | Out-Null
Copy-Item -LiteralPath $env:SHIFT_RE_TOOL -Destination "$run/shift-re-tool.exe"
$env:SHIFT_RE_TOOL = (Resolve-Path "$run/shift-re-tool.exe").Path
python -B tools/parity/ghidra-mcp.py --game fh2 --print-target
python -B tools/parity/export-decomp.py --game fh2 --program tu2 --mode index --oracle-bin-dir $env:SHIFT_ORACLE_BIN
python -B tools/re/fh2_index.py build --oracle-bin-dir $env:SHIFT_ORACLE_BIN
python -B tools/parity/setup-truth.py --game fh2 --inventory-only
python -B tools/parity/audit-coverage.py --game fh2 --out "$run/coverage.json"
```

The index export uses a temporary project. Publication creates a validated manifest and switches only the index pointer. Use `--mode filter --filter HEX` for a single function. Filtered and limited exports stay isolated. Keep previous snapshots in place for readers. A legacy decompilation may still supply bodies and bad-instruction warnings while the graph comes from a sealed index. Look at both statuses. Queries check source anchors and hashes. After changing inputs, rebuild and remeasure.

```powershell
python -B tools/re/fh2_evidence.py --field ResetIfFellThisLow
python -B tools/re/fh2_index.py query ResetIfFellThisLow
python -B tools/re/fh2_index.py query 82D0AAD8 --limit 5
python -B tools/re/fh2_index.py query 'media/gamemodes.zip!anthem/barnfinds.xml'
```

Follow the field to its string references, containing ranges, reviewed labels and generated definition. Distinguish direct calls, tail jumps, unresolved targets and computed calls. Candidate labels can be wrong. An asset index hit lists candidate sources. Check the winning bytes through the VFS. Never infer execution from a call edge or a file open.

## Reproduce and check

Use the [seven-input procedure](../parity/LIVE_EVIDENCE.md) for parity. To avoid publishing over another agent's results, run the following in a new directory. One process at a time owns the comparison controller. An ordinary measured parity failure also yields a nonzero exit. Inspect the diagnostics and run the whole set.

```powershell
Get-ChildItem config/parity/*.xpad.json | Sort-Object Name | ForEach-Object {
  $id = $_.Name.Replace('.xpad.json', '')
  python -B tools/parity/compare-live-session.py @live --timeline $_.FullName --out-dir "$run/suite/$id"
}
python -B tools/parity/verify-live-runs.py @live "$run/suite"
```

To study later opponent behavior, reuse the existing neutral-ended input and extend only the observation time. This writes a diagnostic record outside the parity set. Use `--side oracle` and `--side shift` with distinct directories if collecting separately. Supply the respective directories to the final command in that order.

```powershell
$race = "$run/diagnostic"
python -B tools/parity/observe-race.py @live --timeline config/parity/slice3_championship_race.xpad.json --coast 85 --out $race --generated $generated
$env:SHIFT_ORACLE_TRACE = (Resolve-Path "$race/oracle/oracle_trace.jsonl").Path
python -B tools/parity/vehicle_evidence.py $env:SHIFT_ORACLE_TRACE --run "$race/diagnostic.json" --binary "$env:SHIFT_ORACLE_BIN/lavender_shift.exe" --generated $generated --census "$race/census" > "$race/vehicles.json"
python -B tools/re/fh2_index.py samples "$race/census"
python -B tools/parity/compare_vehicle_evidence.py @live $race $race > "$race/grid.json"
```

The census maps observed entries. CPU samples use a separate `samples.csv` with `source_file,source_line` and `capture.json` with the codegen fingerprint and executable hash. Inspect unknown counts. A sampled line maps to a source span and possibly an inferred instruction.

The grid report requires matching media, input schedule, build, seed, clocks, checkpoints and one route with a unique set of mounted start transforms. It reports the native settled offset, bounded by 1 m and a quarter of the adjacent grid spacing. This is a matching tolerance. The recorded positions remain unchanged. A roster match does not guarantee an identical AI driver, trajectory or simulation tick. A zero wheel sample can be brief. Check supporting slots against commit and eviction order. Keep raw checkpoint cursors, nearest geometric gates, static ground and recovery requests distinct.

## Verify an earned championship

These single-event diagnostics restart the game. They cannot verify continuous play.

When testing historical series reports after rebuilding the reader, create a separate `drive_series.py --preflight` directory with the archived executable and earned profile. Set `SHIFT_SERIES_PREFLIGHT` to its `inputs.json` for the mounted test. Preserve the old manifest. A new preflight verifies current parsing against historical inputs and cannot certify the build that recorded those runs.

Use an earned Shift state at the first destination and a new output path. Preserve the original profile and executable through verification. The destination controller checks the mounted roster, threshold, itinerary, starting grid and activation zone. Preflight reads the inputs without launching the game. A live run copies the profile, drives one event using XInput, confirms the results and checks the closed save.

```powershell
$env:SHIFT_EARNED_PROFILE = (Resolve-Path .local/career-probe/map-behavior/arrival-reload-profile).Path
$initial = @('--profile', $env:SHIFT_EARNED_PROFILE, '--entry', 'picker')
python -B tools/race/drive_destination.py "$run/first" @initial --preflight
python -B tools/race/drive_destination.py "$run/first" @initial --expect nonpodium
if ($LASTEXITCODE -ne 0) { throw "Inspect the first result before continuing" }
$event = (Get-Content -Raw "$run/first/verified.json" | ConvertFrom-Json).event
python -B tools/race/drive_destination.py "$run/replay" --profile "$run/first/profile" --entry roam --event $event --speed 190 --check-map
```

Each subsequent run takes the preceding closed `profile`. Omit `--event` for the next unplayed race or retry. Use `--expect podium`, `repeat`, `improved` or `qualified` to require an observed outcome. The speed setting controls the pad driver. It cannot guarantee a finish place. Inspect screenshots and logs if an approach stalls. Compare balances at results and after Continue, then check the next reload for duplicate awards. A non-podium must stay replayable. Qualification needs distinct podiums, including when a player changes divisions.

The probe checks the first logged credit and XP balances against the source save. Check `event-map.png`, `prompt.png` and `entry-menu.png` together for the same mounted event. The map capture requires free-roam entry. Use `--difficulty-steps -3` for a separate easier diagnostic from Above Average. Confirm both difficulty captures before comparing runs. Speeds above 120 km/h enable curvature-based pad steering and braking from the mounted OWT. These settings apply only to the Shift driving diagnostic.

For passing, `--lane` is a signed fraction of the mounted OWT half-width. Changing the driving line affects pad inputs only. For a lower podium before a faster replay, `--follow-leader` slows the driver near the leading rival using the live race log. The result checker always reads the actual finish. A non-podium is useful evidence even after every event has a finish. Keep failed checks and start retries in new directories.

After qualification, set `$qualified` to the verified run directory. Reload its closed profile, drive the next road trip and check the old trophy history and new hub unlock. This uses the active set from the save, the mounted destination area and the NAV network. The road trip diagnostic skips intro movies. Run the same command without `--resume-trip` in a separate directory for the fresh opening with movies.

```powershell
python -B tools/race/drive_opening.py "$run/next" --resume-trip "$qualified/profile" --speed 70
```

Use [controller-only career observation](../parity/ORACLE_CAREER.md) for an isolated original-game profile, paired result observers and the historical first-loss comparison.

## Inspect other subsystems

```powershell
python -B tools/re/fh2_inspect.py ui4 h_map
python -B tools/re/fh2_ui_trace.py $env:SHIFT_ORACLE_TRACE
python -B tools/re/fh2_activation.py --event 217
python -B tools/re/fh2_inspect.py event 314 --car-id 2161
python -B tools/re/fh2_inspect.py event 217 --car-id 2161
python -B tools/re/fh2_inspect.py event 561
python -B tools/re/fh2_inspect.py engine 2161
python -B tools/re/fh2_inspect.py cue Accept
python -B tools/re/fh2_inspect.py snapshot Paused
python -B tools/re/fh2_inspect.py snapshots $env:SHIFT_ORACLE_TRACE
$env:SHIFT_DRAW_LOG = (Resolve-Path ../lavender-shift/.local/shader-discovery/fr-2x/draws.jsonl).Path
python -B tools/re/fh2_inspect.py draws $env:SHIFT_DRAW_LOG
```

UI4 reports join FBF data, BSG scene nodes and BGF bindings. Follow unresolved references explicitly. A draw group is evidence from one recorded frame. Neither a bank entry nor a mixer index proves audibility. Retain unresolved IDs.

## Share and invalidate a finding

Draft a JSON object under the run directory. Use a new lowercase hyphenated `id`, a question, finding, parser, consumer, observation, negative case and independent engine test. The exact keys are `question`, `finding`, `parser`, `consumer`, `observation`, `negative_case` and `engine_test`. Use `confidence` of `candidate`, `inferred` or `observed`. Supply `functions` as eight-digit uppercase function starts and `asset_keys` as full virtual keys. Each item in `dependencies` needs a file `path` and `role`. Include all six roles `asset`, `parser`, `consumer`, `runtime`, `negative` and `test`. Each asset needs its exact `key` and the extracted winner. An observed record requires the clean run manifest and corresponding raw trace. Include any other scripts, reports and inputs used by the conclusion.

```powershell
python -B tools/re/fh2_claims.py add "$run/draft.json"
python -B tools/re/fh2_claims.py query mixer-startup-v2
python -B tools/re/fh2_mcp.py
```

The local store is `.local/truth/fh2/claims`. Publication is exclusive. Rebuilds, changed dependencies or different mounted winners invalidate matching records. Read both `claims` and `invalid` in search results. Write a successor with a new ID and preserve the invalidated record. Do not commit claims or extracted content.

Launch the last command as a local stdio server using a Python environment with the MCP SDK. Set the environment variables above on the server. Its read-only tools are `lookup`, `inspect_asset`, `inspect_activation`, `inspect_capture`, `inspect_progress` and `inspect_series`. No caller supplies a filesystem root or executable. CLI queries work without that SDK.

`inspect_activation(event_id=217)` joins mounted activities to world objects. It identifies a trigger independently of unlock state. `inspect_capture(kind="ui_activity")` examines a bounded prefix of the configured trace. Guest UI requests and skipped loading minima cannot establish visible scenes or binding changes.

Set `SHIFT_PLAYER_DATABASE` to an offline, exported `PlayerDatabase.sqlite` for a read-only progression query. For championship progress supply the matching `ForzaProfile.body` from the same closed export. The server reads the optional body from its environment. Neither tool writes to the export.

```powershell
$env:SHIFT_FORZA_PROFILE_BODY = Join-Path (Split-Path $env:SHIFT_PLAYER_DATABASE) 'ForzaProfile.body'
python -B tools/re/fh2_progress.py $env:SHIFT_PLAYER_DATABASE --set-id 1 --body $env:SHIFT_FORZA_PROFILE_BODY
python -B tools/re/fh2_claims.py query castelletto-podiums-v1
```

Or call `inspect_progress(set_id=1)`. Read `championship.matches_requested_set` first. The body can describe a different active set from the historical results requested. A missing body yields a null championship. The named trophy slots must agree with the active set's mounted type-zero event IDs, required count and number of podiums. Compare race results, event results, per-bucket bests, unlocks, trophy slots and garage ownership separately. The presence of a car cannot establish its origin. Keep snapshots and results private.

For the optional transport check, set `SHIFT_MCP_AUDIT=1` and run `python -B -m unittest discover -s tools/re -p test_fh2_mcp.py` in that SDK environment. Supply `SHIFT_EXPECT_CLAIM` to require a particular current dispatch claim. If `SHIFT_SERIES_RUN` is set the test also revalidates the complete local championship. Leave it unset during capture.

Run `python -B -m unittest discover -s tools/parity`, then repeat for `tools/re` and `tools/race`. Mounted tests are opt-in via the media and reader environment variables. See the [mounted guide](MOUNTED_EVIDENCE.md) for historical collision checks. Full corpus and game captures stay local.
