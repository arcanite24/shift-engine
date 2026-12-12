# FH2 tooling measurements on 2026-12-11

Historical coverage only. Follow the [current handoff](../FH2.md) and consult the [tool reference](../../tools/re/FH2_WORKFLOW.md) as needed.

| Former phase | Implemented and exercised | Evidence still needed |
| --- | --- | --- |
| P0 | Explicit VFS winners and row diffs, shared TU2 target selection, disposable Ghidra projects, immutable exports, rebuilt coverage and strict seven-input verification. Synthetic tests are wired into CI. | Keep the strict XML errors on the five structural scans. The scorecard must stay closed on incomplete historical evidence. |
| P1 | Full function and edge index, execution census, mounted collision queries, controller-clock joins, wheel, tile and recovery probes. Matched eight-car grids and both result fields on all four Castelletto races. | No positive original opponent recovery in the four races. An observed non-black controller capture includes window latency. |
| P2 | Local immutable claims and read-only MCP queries, UI4 binding, draw, event, activation, reward and mixer inspection. | Guest file opens do not identify the active UI4 slide. Confirm the award path separately when the player earns a car. |

### Measured results

- Local verification ran 72 RE tests with the mounted inputs and MCP SDK, 48 parity tooling tests, 10 race tooling tests and 119 non-corpus CTests. All succeeded. The quality check reported 61 soft warnings. Provenance checks found no guest symbols in engine sources. The current local claims for reset criteria, podiums, the Festival Circuit cell and mixer startup revalidated. The older mixer and Sisteron records were rejected on changed dependencies.
- The explicit VFS resolved all 78 checked XML, BGF, FBF, FEV and FSB overrides to the expected TU2 content. The refreshed audit measured 48.26% static coverage. Of 1,129 mounted XML files, 1,124 parsed strictly and five required structural scanning. The strict errors remain in the inventory. Gameplay progress requires separate evidence.
- The sealed graph covered 85,666 function ranges with 317,466 direct edges, 8,815 tail edges, 49,853 indirect sites and seven unresolved direct targets. The index retained 19,331 legacy decompilations as unsealed evidence and marked 389 with bad instructions. The live census recorded two instrumented function entries. It does not measure total execution coverage.
- The refreshed seven-input run on the career probe build had clock samples bracketing all 47 checkpoints. Four met the smoke criteria (cold boot, festival hub, championship race and garage). Arrival, free roam and activities did not. **SMOKE_ONLY (PARITY FAIL — GAPS OPEN)** applies to the suite. No input met all strict floors. The private checkpoint and audio reports in `.local/tooling/career-verification` preserve the tracked scorecard. `career-verified.json` has no trace errors. All seven strict failures correctly return exit 1. This run omitted video.
- Sisteron route 411, starting position 05, had the first opponent loss in each extended run. TU2 recovered contact in five ticks after tile 6513. Shift regained contact in about 50 ms after tile 6262. The positions differed by about 153 m. Neither observation shows the cause of the historical falls. All 217,125 accepted wheel windows in the extended Lavender capture had a last slot in the replayed live set. No recovery request appeared in 37,207 AI checks.
- The earlier garage capture had an eviction between ticks 2924 and 2925 with four buffered wheel observations for the same slot. That record stays rejected. The new probe timestamps the last accepted hit per wheel under the residency lock. Replaying commit and eviction lifetimes verified 12,945 timed observations in the new garage capture and 149,563 across the seven inputs. See `.local/tooling/career-residency.json`.
- For car 2161 the mounted campaign bucket matched event 314 and differed for 217. Event 561 listed reward car 513 at first place. All 53 solo trigger zones resolved to world objects. The map query found 533 scene nodes and 100 contracts. The draw log contained 2,528 draws across 52 consecutive target groups. The UI bank resolved Accept and left DenyAccess unresolved.
- TU2 mixer constructor 82D2CFD0 sets the group slots to 45. The switch at 82D34400 rejects values at or above 44. The verified 44-entry XML and Fattoria recording yielded 17 transitions and no unknown words after separating this initial value. The private claim `mixer-startup-v2` binds the generated functions and raw observation. The first 522,542 bytes of the same recording contained 31 UI requests and a skipped loading minimum. They do not identify an active scene.

The earlier `sisteron-contact-v2` record is retained as historical evidence. Rebuilding the probes invalidated it. The current `festival-cell-v1` record binds event 217 to the mounted DB, route, OWT, collision index, tile, Shift records, original run, source and tests. Use the [agent runbook](../../tools/re/FH2_WORKFLOW.md) to revalidate local claims.

### Earned Shift championship · 2026-12-11

A windowed run from a copy of the earned Castelletto arrival used the mounted ISO and TU2, a 72 km/h controller target and the diagnostic build. It saved 10109 and advanced to destination set 3. The player finished eighth each time. Net changes were +32,350 CR, +5,337 XP, +1 wristband and no garage change. The selected car matched Shift's division and differed from the individual campaign buckets on all four events. Neither the save deltas nor the bucket check proves the retail award or eligibility rule.

| Event | Route | Opponents finished | Falls | Recoveries | AI body contacts at or above band | Active AI pair contacts at or above band |
| --- | --- | --- | --- | --- | --- | --- |
| 217 | 243 | 7/7 | 0 | 0 | 0 | 0 |
| 240 | 2264 | 7/7 | 0 | 0 | 0 | 0 |
| 223 | 4151 | 7/7 | 0 | 6 | 3 | 4 |
| 5 | 4251 | 7/7 | 0 | 3 | 4 | 1 |

Both severity bands were 12 m/s in the mounted RaceFeats data. Pair counts exclude mixed and post-finish events. These are contacts, not confirmed crashes. Eight recoveries reported a stuck car and one reported low speed. The next sample after each placement had four supporting wheels, the same gate number and an offset under 0.20 m within 84 ms. This is native behavior. The corresponding Lavender observation remains open.

The series verifier matched 80,867 vehicle samples and all 171 streaming swaps. At the older A1b loss on route 243, slot 1, race time 35.70833 s, this run had two wheels on route tile 1215 and two on local tile 1214. The positions differed by 2.46 m. The older capture lacks committed-mesh evidence. The later route 4251 also changed length from 5,586.85 m to 5,646.18 m. Compare the affected race separately.

Local evidence files are `.local/tooling/series-check.json`, `grid.json`, `grids-audit.json` and `final-verified.json` under the same directory. The seven inputs and the extended Sisteron observation did not contain the four matching Lavender grids. Use [controller-only career observation](../../tools/parity/ORACLE_CAREER.md) for the separate Castelletto runs.

### Festival Circuit loss comparison

The closed capture `.local/tooling/event-217` matched event 217, race 24 and route 243. `joined-217.json` rechecked the two Shift runs and this one original recording. The other three routes are deliberately absent from this individual report. Shift slot 1 maps to `start_location_00` in both runs. The same authored position maps to lifetime 39 in the original. Driver identity and driving lines can differ. The player wrapped three times. The opponent crossed COL cell 3991 six times during the observation window, including continued driving past the opponent's race time. Its tracker held the end value. Do not interpret the six visits as six scored laps.

| Closest step | Distance to historical loss | Sampled branch | Wheel contacts | Last observed mutation of tile 1215 | Ticks without contact around sample |
| --- | ---: | --- | ---: | --- | ---: |
| 18015 | 7.20 m | full | 4 | commit | 0 |
| 22880 | 2.40 m | skip | 0 | commit | 474 |
| 27867 | 6.96 m | full | 4 | commit | 0 |
| 32676 | 2.41 m | skip | 0 | evict | 1,621 |
| 37457 | 7.13 m | full | 4 | commit | 0 |
| 42207 | 2.42 m | skip | 0 | commit | 1,649 |

At step 22880 all four primary tests missed. Lifetime 39 last had one accepted hit on tile 1124 at step 22547. For the next 474 ticks the sampled branch stayed on `skip`, minimum Y was 149.95 m, and there were zero accepted primary hits, AI reset checks, requests or placements. Two wheels regained contact on tile 1311 at step 23022 and all four did at 23023, still on `skip`. This directly measures contact returning without an observed route reset. Across separate visits the local tile was sometimes present and sometimes absent during contact loss. The cached-face path and exact alternate motion mechanism remain unmeasured. The earlier Shift fall cannot be attributed to steering or residency by this comparison alone.

### Original Castelletto runs and progression

Private report `.local/tooling/chain.json` verifies the initial profile, all three handoffs, DB and OWT receipts, eight unique starts per grid, career and reward IDs, finish places and trace digests. It covers 135,344 simulation ticks and 2,463,602 timed wheel observations with a known slot across four closed recordings. Each of those observations matched a committed lifetime. The starting profile had two earlier first places. All four controller runs finished eighth using bucket 8. This measures two new finishes and two replays on the same profile. No untouched-arrival or winning playthrough is implied.

| In play order | Event / race / route | Reward row bucket | Opponent recovery checks | Credit changes from first place signal onward | Persisted best place |
| --- | --- | ---: | ---: | --- | ---: |
| Fattoria Sprint | 223 / 30 / 4151 | 23 | 22,834 | +2,936 then +2,500 | 8 |
| D'Oro Cliff Race | 5 / 5 / 4251 | 29 | 29,042 | +2,635 | 1 |
| Festival Circuit | 217 / 24 / 243 | 36 | 136,152 | +4,469 then +2,500 | 8 |
| East Park Trail | 240 / 47 / 2264 | 34 | 24,179 | +2,458 then +2,500 then +10,000 | 1 |

The intervals include other balance changes. Fattoria also added 1,500 CR before the place signal and Festival Circuit added 500 CR. Do not sum the changes into a prize formula. No opponent fall writer, request or route-placement return appeared in 212,207 checks. The player latch in free roam after Fattoria is outside this count. The data cannot establish what would occur on a positive request.

The private record `reset-criteria-v1` connects the mounted AIRacing field reader 82CFA6F8 to the reset block transfer at 82CF9E28 and the comparison at 82D0AAD8. All three mounted profiles share the -50 m and 3 m/s thresholds and 25 s slow interval. No checked opponent sample was below -50 m. The longest continuous sequence of checked samples below 3 m/s was 0.8324 s. [The recovery audit](../../tools/parity/recovery_audit.py) correctly returns exit 1 with `--require-placement` on this chain.

A separate controller test parked the player on Festival Circuit during repeated opponent approaches. From step 6400 the nearest opponent came within 2.92 m between sampled positions and the lowest opponent speed was 4.10 m/s. This does not establish a collision. Over the entire diagnostic race window the probes counted 79,389 checks, zero fall writes, zero requests and zero route placements. The private `.local/tooling/parked-217.json` report accepted the capture but rejected it as a championship result. The player did not finish. Keep this test outside the four-run chain.

**Career blocker for the gameplay owner.** The mounted set 1 requires four trophies. TU2 824E8ED8 selects the type-zero events. In active state 1, 824E75A0 accepts places 1 through 3, improves a trophy only on a better place, and counts each event once. Reaching the threshold sets state 2. 824E7368 writes the named profile fields and 824EA3C0 restores them by event ID. The in-memory finished counter increments before validation. An eighth-place return bypasses this routine's write. Avoid deriving a persisted trophy or active championship count from result rows.

In all five closed profile snapshots the two prior trophies were still for 5 and 240. The final save had four event results and four race results, two trophies, two stored events finished, zero championships completed and destination set 1 still active. The Shift run above advanced after four eighths. Review [finalization](../../games/fh2/src/fh2_road_trip.cpp#L217) and [completion recording](../../games/fh2/src/fh2_road_trip.cpp#L353) before treating a finished series as a qualified championship. Preserve replayable events and test a first podium, a repeat podium, a better podium and an eighth. The private claim `castelletto-podiums-v1` records the sources. This tooling change leaves gameplay untouched.

### Original save evidence

Read-only inspection of 14 distinct archived player databases found a partially played first destination in the Lavender `user-aot` snapshot. Events 5 and 240 had results. Events 217 and 223 were unlocked without results. Showcase 561 had no unlock or award. No inspected snapshot was an untouched arrival. The later `freeroam` seed recorded first-place results for all five, with `RoadTripEventProgress.CarBucket` equal to 8 across all five. The four individual campaign bucket IDs differ from 8. An exact campaign bucket check alone would contradict those stored results.

For 561, the later seed had `RewardCarAwarded=1`, one copy of mounted reward car 513 and no matching `Career_EventCarsClaimed` row. The earlier snapshot had no copy of that car. These two snapshots do not establish order between all events, prove the award call, or identify the amount paid. Recheck using the [offline progress query](../../tools/re/FH2_WORKFLOW.md#share-and-invalidate-a-finding). The private reports are `.local/tooling/early-progress.json` and `.local/tooling/later-progress.json`.
