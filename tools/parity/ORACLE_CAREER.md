# Controller-only career observation

This procedure records an isolated diagnostic in Lavender. It creates no parity timeline. Use [the standard suite](LIVE_EVIDENCE.md) for synchronized parity measurements. Keep the same binary for all four event captures. Save new diagnostics under ignored paths.

From the Shift root, set the [mounted paths and frozen executables](../re/FH2_WORKFLOW.md#select-one-build). Use an earned, closed Lavender user directory that contains a real player database. The command copies profile files into a new directory and configures the normal untuned controller. The original user directory must remain unchanged. The instrumentation in the sibling Lavender source needs both the vehicle probes and the passive career and reward observers. Build it before entering a session.

```powershell
$earned = (Resolve-Path ../lavender-shift/.local/user-aot).Path
$capture = "$run/original"
python -B -u tools/parity/oracle_session.py @live $capture --profile $earned
```

Only one application at a time may use the shared oracle pad. Each prompt accepts ordinary XInput actions. A blank line captures the running application. The window image is stored under `oracle/view-*.png`. Every command releases the controller on return. Use `quit` to close via the window and flush the log. Abrupt termination leaves an unverified run.

| Input | Effect |
| --- | --- |
| `a`, `x`, `back`, `up` | Tap the named button. |
| `rt=90+lx=-6000:0.5` | Hold the specified controller axes for half a second. |
| `-:2` | Observe without an input for two seconds. |
| `drive event 223 78 300` | Follow mounted NAV roads to the game's event activation sphere at up to 78 km/h for up to 300 seconds. |
| `drive race 223 112 600` | Follow the TU2 event's mounted OWT line while its career component is active. |

For example, continue from the title with A, approach an unlocked event, use X on the interaction prompt, A on Enter Race and A on Start Race after the grid has loaded. Check the event component before requesting the line. The controller consumes the original game's sampled position, heading and speed. It never writes a guest position, stage, race flag or reward. It can stall, miss a checkpoint or finish behind all opponents. Inspect the latest frame before resuming. Driving speed and controller time limits are test inputs.

Capture the outcome, advance with ordinary controls and wait for a save before closing. Use the **closed** output's `oracle/user` as the next profile if continuing. An earlier private profile remains available for retries. The run manifest includes original and post-exit profile identities, the executable and media identity, the trace hash and the controller log hash. Shift's earned checkpoint cannot substitute for an original save.

Recheck the recorded starts and results using the same mounted inputs and binary paths. Supply one or more closed capture folders and a compatible historical Shift series directory (`SHIFT_SERIES_RUN`) and its closed starting profile (`SHIFT_EARNED_PROFILE`). This comparison only applies to archived linear series captures. Current [single-event runs](../re/FH2_WORKFLOW.md#verify-an-earned-championship) return to free roam.

```powershell
python -B tools/parity/series_observations.py @live --profile $env:SHIFT_EARNED_PROFILE --require-results $env:SHIFT_SERIES_RUN $capture
```

Read `missing_routes`, `rejected_captures` and `missing_corroborated_results`. An opened XML alone proves nothing about race entry. Check the grid bijection, vehicle lifetimes, both active component IDs, checkpoint cursor, place, wheel support and recovery evidence. A place field and a credit change do not establish a payout formula. Compare persisted event rows and garage ownership independently with the [progress query](../re/FH2_WORKFLOW.md#share-and-invalidate-a-finding).

For a continuous profile supply four closed diagnostic directories in play order. Use one race per directory. Keep configured timelines out of this command. The optional historical directory must contain a bracketed loss on an earned route.

```powershell
$captures = @("$run/event-223", "$run/event-5", "$run/event-217", "$run/event-240")
python -B tools/parity/series_observations.py @live --profile $env:SHIFT_EARNED_PROFILE --require-results --require-chain --original-profile $earned --compare-loss .local/a1b/series $env:SHIFT_SERIES_RUN @captures > "$run/chain.json"
if ($LASTEXITCODE -ne 0) { throw "Unverified chain. Review $run/chain.json before continuing." }
```

`--require-chain` checks continuity of successive profile hashes, the controller's mounted DB and OWT receipts, and both place fields on one distinct grid per run. Set `$earned` to the exact initial profile directory used for the first race. The initial save can already contain earlier results. Use the final profile to confirm whether a replay replaced an earlier best result.

`--compare-loss` rechecks Shift telemetry and committed meshes. It binds the affected native slot to the same authored grid position in both Shift runs. The report separates contiguous visits to the corresponding COL cell. A raw checkpoint wrap can span multiple visits. Inspect the closest XZ offset, direction of travel, gate, last cell mutation and contact at each visit. The output also brackets a zero-contact interval when present. Different routes through the corner and different drivers remain possible. A distant closest approach cannot diagnose the original fall.

For each opponent, `support_by_branch` counts test and hit windows alongside the sampled dispatch fields. A skip sample can contain wheel tests. The branch word is a point sample and the tests cover the preceding sampling interval. `last_accept_qpc_ns` times the last accepted face per wheel. A later eviction in that interval does not invalidate an earlier accepted hit. Look for the recovery condition, request and placement in one opponent lifetime. Exclude player latches outside the race.

Run this additional check on the verified chain. It reads the raw traces again, reconciles lifetimes and totals, and compares only settings shared by all mounted AI profiles.

```powershell
python -B tools/parity/recovery_audit.py --require-placement "$run/chain.json" @captures
```

The optional flag returns exit 1 in the absence of an observed branch, request and placement return on the same opponent. A cleared flag or missing AI sample breaks the link. The longest interval below the slow-speed threshold uses sampled speed and simulation step duration from consecutive checked ticks. It cannot establish a hidden timer or an active AI profile. A placement return still needs a subsequent supported pose to prove recovery.
