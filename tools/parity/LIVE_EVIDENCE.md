# FH2 live evidence

Run the synthetic checks without a vault or a game launch.

```powershell
python -B tools/parity/test_live_evidence.py
python -B tools/parity/diff-trace.py --self-test
python -B tools/parity/compare-live-session.py --self-test
python -B tools/parity/scorecard.py --self-test
```

## Local capture

Use Windows, a visible desktop, a Lavender build with QPC and sample sequence output, the matching Shift build, and an extracted FH2 disc and TU2. The default vault is `.local/truth/fh2`. For a different setup pass the same `--carview`, `--oracle-bin-dir`, `--disc-dir`, `--update-dir`, and `--seeds-dir` options to comparison and scoring. Each asset directory needs its corresponding `disc-catalog.json` or `update-catalog.json` in its parent. Every mounted file is rehashed. The configured freeroam seed requires both an oracle profile with PlayerDatabase and a Shift state save. Fresh uses isolated empty profile directories.

For FH2 scope follow the [current handoff](../../docs/FH2.md). Use the [private regression commands](../re/FH2_WORKFLOW.md#reproduce-and-check) for investigations. Run one comparison at a time because the pad mapping is shared. Omit `--record-slice` for an investigation. Recording replaces the tracked live summary for that input and updates the SDL audio report when available. A new build or incompatible schema starts a new set. Keep local copies of earlier reports in a separate directory if needed. The output directory contains scratch profile directories which the controller clears before every run.

### Publishing tracked results only

```powershell
Get-ChildItem config/parity/*.xpad.json | Sort-Object Name | ForEach-Object {
  python -B tools/parity/compare-live-session.py --timeline $_.FullName --record-slice
}
python -B tools/parity/scorecard.py --game fh2 --check-gates --out-dir .local/fh2-score-check
```

The scorecard checks all seven configured inputs against the current timeline bytes, both seed trees, executable and harness hashes, catalog-verified media, input transitions, clock anchors, checkpoint measurements, raw audio and visual gates, and the recorded strict flags. Legacy or partial data cannot open the gate. A zero exit status also requires valid pillar evidence and both stability tiers. Omitting the scorecard output override updates the tracked scorecard and local dashboard.

## Diagnose a clock failure

Use the exact run's timeline, trace files and two controller anchors. Timestamps are machine-wide QPC nanoseconds. The controller reports its first observed non-black window capture, then starts the input schedule at a separate timestamp. The observation includes window capture latency. It does not identify GPU scanout time. A media file opening confers no evidence of residency or playback.

```powershell
$id = 'slice0_cold_boot'
$dir = ".local/truth/fh2/reports/live_sessions/$id"
$session = Get-Content -Raw "$dir/session_parity.json" | ConvertFrom-Json
python -B tools/parity/diff-trace.py --timeline "config/parity/$id.xpad.json" `
  --oracle "$dir/oracle/oracle_trace.jsonl" --shift "$dir/shift/shift_telemetry.jsonl" `
  --oracle-zero-qpc-ns $session.oracle_run.timeline_zero_qpc_ns `
  --shift-zero-qpc-ns $session.shift_run.timeline_zero_qpc_ns --out "$dir/recheck.json"
```

Inspect `errors`, `dropped`, and each checkpoint's `skew_ns`. Each stream must start at sample sequence zero, advance continuously and bracket every checkpoint on both sides within one 30 Hz interval. Missing, malformed, unclocked and truncated streams fail. Menu samples can lack player state. The report keeps local positions separate from Shift world coordinates. Supply `--local-to-world` only with a verified 3×4 affine transform JSON for the observed frame. When a trace is invalid or a finding lacks independent evidence, leave the question open.
