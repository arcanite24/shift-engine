# FH2 development

## Current handoff

**M1 manual acceptance remains open; M1.5 (scalable open-world streaming) and M2 (Vulkan validation, traffic, collisions/recovery/AI, rewind & sustained streaming soak) are now implemented and verified on frozen build `f1b5c5a8527a` (`.local/tooling/m2-final-bin/carview.exe`):**

- **Zero live FH2 Vulkan validation/sync errors (`f56e354c`):** Rebound `shadow_sets_*` and `env_frame_sets_` after cubemap swaps (`showroom_multi_title_hooks.cpp`), enabled `VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR` on secondary showroom pipelines (`showroom_pipelines.cpp`, `showroom_vfx.cpp`, `showroom_lights.cpp`, `showroom_sky_upload.cpp`), and fixed cross-frame `msaa_color_`/`final_image` sync2 `srcAccessMask` (`renderer_frame.cpp`). Verified `0` VUIDs and `0` sync hazards under `VK_LAYER_KHRONOS_validation 1.4.363` + `VK_LAYER_VALIDATE_SYNC=1` across `123/123` non-corpus CTests and live windowed FH2 driving (`m2-vk-val-live` 179 swaps, `m2-rewind-live-v2` 907 swaps).
- **Traffic & Drivatar reliability (`a0eb2d21`):** Synced physics-promotion wheel hubs, radii, and OBB extents to validated `.carbin` mesh bounds in `open_world_traffic_host.cpp` and fed active non-hidden Drivatars into `population_->step(...)` obstacles so civilian traffic yields/brakes cleanly around Drivatars (`open_world_traffic_host_tests` + `fh2_road_gameplay_test` pass).
- **Collisions, recovery & AI pack robustness across all 4 Castelletto events (`ef20cefc`):** Added multi-span curvature lookahead for dense OWT v2 splines (`spline_ai_path.cpp`), wired `UnifiedSplineAiBrain::recovery_timer_s_` to a cyclic 3-point wall-stuck reverse maneuver, and broke player skidmark ribbons on missed-checkpoint/off-route recovery teleports (`race_field.cpp`). Verified across all 4 Castelletto events (`217`, `240`, `223`, `5`): **`0` AI stuck recoveries, `28/28` AI finishes, `0` collision falls, `0` arena resets**.
- **Live Rewind across streaming/residency boundaries (`4e53c73b`):** Added synchronous Priority-0 collision residency fallback when rewind crosses outside the active local collision window, broke skidmark ribbons and reset RPM derivative on resume/cancel, synced `prev_player_lap` and `sim_elapsed_sec`, and captured/restored FH2 HUD race/lap clocks and start-line crossing state (`game_session_sim.cpp`, `game_session_loop.cpp`, `fh2_director_sim.cpp`). Verified live under Vulkan validation (`m2-rewind-live-v2`): 225.8 m 3-step free-roam rewind across 6 swaps, 0.08 m cancel accuracy, and in-race `00:21.608 → 00:13.875` clock rollback (`0` VUIDs, `0` sync hazards, `0` falls).
- **Sustained 60 Hz & 144 Hz streaming/memory soaks (`m2-soak-60hz`, `m2-soak-144hz`):** 15-minute 60 Hz open-world tour (`53,645` frames, `3,670` swaps, 5 live rewinds: `frame_ms` p50 `16.60 ms` / p99 `16.75 ms`, flat VRAM `1,545 → 1,542 MB`, RAM plateaued cleanly at `~5.2 GB` WS after Ultra-tier caches filled, `0` arena resets, `0` falls) and 5-minute 144 Hz soak (`41,454` frames, `2,989` swaps: `frame_ms` p50 `6.89 ms` / p99 `7.24 ms`, `0` arena resets, `0` falls).

See [M2 integrated freeze](backlog/FH2_EVIDENCE.md#m2-integrated-freeze-vulkan-validation-traffic-ai-recovery-rewind--streaming-soak) and [M1 integrated freeze](backlog/FH2_EVIDENCE.md#m1-integrated-freeze-and-player-report-fixes). All `123/123` non-corpus CTests (with `VK_LAYER_VALIDATE_SYNC=1`), `10/10` mounted FH1/FH2/FM3/FM4 corpus tests, `72` `tools/re` + `48` `tools/parity` + `24` `tools/race` tests, 60 Hz stationary flicker burst (`0.0075%` car / `0.0044%` world / `0` spikes, `passed=True`), quality/baseline, provenance, and `clang-format` checks passed. The seven-slice live regression suite (`m2-final-suite`, verified by `verify-live-runs.py`) bracketed all `47/47` checkpoints with zero trace errors, `2/7` smoke (`slice3`, `slice5`), `0/7` strict (**SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**).

On this workstation `.\.local\tooling\m2-final-play.ps1` (`-Check` verified) selects the frozen `f1b5c5a8527a` build, a fresh empty controller profile (`.local/tooling/m2-final-controller/profile`), `SHIFT_ASYNC_WORLD_TRANSFER=1`, and streaming, collision, incident and physics logs. Prior launchers (`m1-final-play.ps1`) and [original D’oro logs](backlog/FH2_EVIDENCE.md#doro-controller-log-review) remain intact.

**Remaining proof.** Automated M2 diagnostics and earned-save checks remain strictly separate from manual M1 player acceptance and Q018 strict parity. Do not close M1 until one continuous manual controller playthrough from an empty state root (boot → Huracán arrival → starter → Castelletto 4 distinct podiums + non-podium/repeat/improved checks → next destination) and both earned-save `Continue` restarts (between-races autosave and post-qualification) are observed on `f1b5c5a8527a`. Next milestone after manual acceptance: **M3** (world exploration, event discovery, hubs, garage, upgrades & fast travel).

## Working agreement

1. The lead freezes one build and owns the live session. Record build identity, media, settings, profile origin and a private capture path. Preserve the original save. Use earned copies for short reproductions only.
2. Play until the first player-visible failure. Record input, expected and observed state and reproduction steps. If the transition works, continue forward. After paths diverge, compare equivalent actions and states before drawing conclusions from frames.
3. Trace the decision and data below. Parallel work must answer that same failure. Implement the smallest underlying fix in the appropriate shared or title layer. Keep unrelated discoveries in the evidence record.
4. Exercise the failure and success cases. Replay through the next handoff in the integrated game. Run focused tests and the [repository regression and parity checks](../AGENTS.md#7-clean-room-provenance-white-box-oracle-parity--anti-hallucination-contract). Report unrun checks and failures separately.
5. Replace the current handoff above with what the player can now do, what was observed on which build, the first open blocker and its evidence, and the next reproduction. Keep this page short.

Defer unrelated refactors, general tooling, bot tuning, optional features and visual polish. Pull in map, AI, streaming, UI, audio or other work only when it impairs this journey. Use the [tool reference](../tools/re/FH2_WORKFLOW.md) on demand. A diagnostic seed, scripted navigation, telemetry-driven steering or a passing test cannot certify a player run.

## M1 exit criteria

Use windowed `carview`, an empty `--state-root`, saves enabled, and normal controller input. Pick one supported starter. Resolve its expected destination, division, and event roster from the mounted retail data. Establish the rules that select and advance them from the matching retail program, then confirm them with a live oracle trace. Carry the same save through these checkpoints.

| Checkpoint | Evidence of playability |
| --- | --- |
| Boot and arrival | Press Start, accept first-run settings, take control of the Huracán, and reach the festival through the authored objective. Driving away from the trigger leaves the objective active. |
| Starter and road trip | Pick, receive, and drive the starter. Follow the route to the expected destination. Verify that distance alone leaves the objective active and the authored world trigger opens the correct division and event menu. |
| Championship | Earn the mounted number of distinct podiums against AI. Check a non-podium, a repeated podium and an improved podium on the same event. A missed checkpoint must be recoverable. Record event IDs, best places, trophies and balance changes. Confirm the qualifying result advances the itinerary once. |
| Save and continue | After the final result, quit normally and use Continue with the same state root. Check the active car, balances, championship result, and next objective, then enter that activity. In a separate run, quit between races after an earned autosave. Verify the oracle's resume behavior, including the correct balances and no duplicate awards. |

Verify the entire journey on one integrated build from an empty state root through the qualifying finish and next destination, with no intervening restart, profile substitution, intro bypass, forced event or stage jump. Check map, minimap, world prompt and actual grid agree. Confirm playable AI, readable standings, working pause and audio, control after Continue and one award per finish. Enter the next championship.

Also perform both restart checks above on earned saves. Keep separate evidence for retries, missed checkpoints and repeated or improved results. Do not close M1 until the continuous run and both resumes are observed. Strict audiovisual qualification remains independent under Q018.

## Later milestones

| Order | Player outcome |
| --- | --- |
| M2 | Drive and race reliably through traffic, collisions, recovery, rewind and sustained streaming. |
| M3 | Explore the world, discover events, use hubs, garage, upgrades and fast travel. |
| M4 | Complete all destinations, divisions, showcases, economy, finale and post-game across saves. |
| M5 | Close remaining presentation and timing gaps in world, materials, UI4, audio and cinematics under strict retail checks. |

## Source rules for gameplay changes

1. **Read the matching retail program for behavior.** Use the Xbox 360 build that matches the oracle's disc and TU2. Follow the decompiled or recompiled guest routine from its caller through the relevant branch and state writes. Record the preconditions, data read, units, side effects, and next state, including failure and retry behavior where relevant. Cross-check uncertain decompiler output against the underlying instructions or a trace at the decision point. Keep guest code, symbols, and instrumentation on the local oracle or tooling side. Implement the observed contract independently and reuse FH1's shared subsystem where it fits.
2. **Read the mounted disc and title update for authored data.** Use the shared VFS and actual overlay precedence. Record the resolved archive member or virtual path and the table, row ID, field, or record that supplies each gameplay value. Read routes, triggers, destinations, eligibility, event rosters, rewards, and assets through the runtime data loaders. Use a disc extraction verified against the mounted source for inspection. Keep derived indexes traceable to their source records.
3. **Distinguish authored data from rules compiled into the game.** Use a local constant only when matching code or runtime evidence shows that the game owns that rule in code. Preserve verified defaults and missing-data behavior. For an unresolved VFS record, join, or branch, record what is missing and stop advancing that handoff until there is evidence. Avoid substituting guessed IDs, coordinates, thresholds, rewards, or timers to make progress appear possible.
4. **Verify the decision and the data together.** Record the title version, routine reference, selected record IDs, and expected before-and-after state in the fix's evidence. Compare the running games at the same event, such as trigger entry, accepted input, result commit, or save restore. Exercise the failure case as well as the happy path. Use screenshots and video to show symptoms and player feedback. The code, resolved data, and state trace establish the cause.
