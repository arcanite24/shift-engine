# FH2 development

## Current handoff

**M1 is open.** On `46213e28ba29` one windowed launch from a copy of the earned Castelletto arrival finished D’oro and Festival Circuit on Medium. Both were P8. Both returned control and paid once. A cold restart kept the Supra, 35,664 CR, 18,803 XP, both P8 records and 0/4. East Park Trail remained selectable. The custom GPS route cleared. See [two races and reload](backlog/FH2_EVIDENCE.md#two-races-in-one-launch).

**Prior build.** On `46d95e1e895d` [two earned Continue checks](backlog/FH2_EVIDENCE.md#gps-distance-and-both-continue-branches) restored the expected car, balances, best places and objective. The qualifying save came from an earlier New Racer diagnostic and the transfer used automated driving. The [East Park Trail descent contacts](backlog/FH2_EVIDENCE.md#sprint-opponents-after-classification) remain open.

**Current build.** `6bc4cb79de67` fixes OWT v2 racing-line displacement decoding (`p + 40` instead of the alternating lane byte at `p + 32`) and preserves v2 offsets on `hold_grid_lane` AI splines. In `m1-doro-line` (fresh copy of `m1-opening-marked/profile`), the player finished P2 (1/4 podiums, 35,689 CR, 6,350 XP), winning AI pace improved from 178.22 s to 155.33 s, world body-contact samples fell from 888 to 161, and the first sharp-turn stuck recovery at (9354.5, 50.2, −7028.1) cleared. However, four opponents (slots 1, 3, 4, 5) still oscillated at full steering lock on the bend near (10106.7, 113.1, −6866) at 83–87 s and piled up stopped at (10099.6, 113.7, −6937) until recovery fired at 123 s. See [D’oro OWT v2 line and pileup](backlog/FH2_EVIDENCE.md#doro-owt-v2-line-and-pileup). The seven-input regression suite (`m1-line-suite`) bracketed all 47 checkpoints with zero trace errors, 1/7 smoke (garage), 0/7 strict (**SMOKE_ONLY (PARITY FAIL — GAPS OPEN)**).

On this workstation `.\.local\tooling\m1-line-play.ps1` selects the frozen `6bc4cb79de67` build, a separate empty controller profile and streaming, collision, incident and physics logs. Use `-Check` before launching. Keep the prior launchers and [original D’oro logs](backlog/FH2_EVIDENCE.md#doro-controller-log-review) intact.

**Remaining proof.** The two-race check began at an earned arrival and earned no podiums. The earlier automated podiums and next-destination reload cannot certify M1. The continuous fresh run, competitive pace, repeated and improved podiums, and both restarts on saves earned during that run remain open.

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
