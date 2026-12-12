"""Check a local capture directory without publishing scores into parity/."""
import argparse
import json
from pathlib import Path
import runpy
import sys

import live_evidence as evidence


def check(directory, args):
    configured = evidence.configured(evidence.ROOT)
    build = evidence.build_identity(args)
    analyze = runpy.run_path(str(Path(__file__).with_name("diff-trace.py")))["analyze_traces"]
    slices = {}
    issues = []
    counts = {}
    for name, (_, tl) in configured.items():
        case = directory / name
        try:
            summary = evidence.parse_json((case / "session_parity.json").read_bytes())
            if summary["slice_id"] != name or summary["seed"] != tl["seed"]:
                raise ValueError("reported identity differs from configured session")
            clocks = {side: evidence.clock_record(summary[side + "_run"]) for side in ("oracle", "shift")}
            trace = analyze(case / "oracle/oracle_trace.jsonl", case / "shift/shift_telemetry.jsonl",
                            tl["checkpoints"], oracle_timeline_zero_qpc_ns=clocks["oracle"]["timeline_zero_qpc_ns"],
                            shift_timeline_zero_qpc_ns=clocks["shift"]["timeline_zero_qpc_ns"])
            compact = evidence.trace_record(trace)
            if compact != evidence.trace_record(summary["trace_diff"]) or not evidence.trace_valid(compact, clocks, tl):
                raise ValueError(f"failed input clock, shutdown, or trace checks: {trace['errors']}")
            counts[name] = len(trace["checkpoints"])
            audio = summary["audio"].get("pair") or {}
            row = {k: summary[k] for k in ("manifest", "strict_parity_passed", "passed", "hard_fails", "gate_failures",
                                           "smoke_passed", "smoke_gate_failures")}
            samples = [{"id": cp["id"], "ms_ssim": (cp.get("metrics") or {}).get("ms_ssim"),
                        "mean_delta_e00": (cp.get("metrics") or {}).get("mean_delta_e00")} for cp in summary["checkpoints"]]
            visual = summary["visual_summary"]
            row.update(trace=compact, clocks=clocks, visual_samples=samples, mean_ms_ssim=visual["mean_ms_ssim"],
                       mean_delta_e00=visual["mean_delta_e00"], audio_lufs_delta_db=audio.get("lufs_delta_db"),
                       audio_envelope_corr=audio.get("envelope_corr"),
                       audio_max_oct_band_delta_db=audio.get("max_oct_band_delta_db"))
            slices[name] = row
        except (OSError, KeyError, TypeError, ValueError, AttributeError) as exc:
            issues.append(f"{name}: {exc}")
    result = evidence.validate_live(dict(schema_version=evidence.SCHEMA, game="fh2", slices=slices), args, build=build)
    return {"trace_errors": issues, "bracketed_checkpoints": counts, "gates": result}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    evidence.add_paths(parser)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    output = check(args.directory, args)
    print(json.dumps(output, indent=2, allow_nan=False))
    return 0 if output["gates"]["valid"] else 1


if __name__ == "__main__":
    sys.exit(main())
