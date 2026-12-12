"""Extend a configured neutral-ended race replay for diagnostics only.

Never registers a parity result. Neither the original input nor the seed is edited.
Use a new directory on every invocation. The two games share one controller.
"""
import argparse
import json
import math
import os
from pathlib import Path
import runpy

import live_evidence as evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    evidence.add_paths(parser)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--timeline", type=Path, required=True)
    parser.add_argument("--generated", type=Path, help="Lavender .local/generated/default for an instrumented run")
    parser.add_argument("--coast", type=float, required=True, help="Seconds to observe after the configured run")
    parser.add_argument("--side", choices=("oracle", "shift", "both"), default="both")
    args = parser.parse_args()
    if not math.isfinite(args.coast) or args.coast <= 0:
        parser.error("coast must be positive")
    for field in ("out", "timeline", "carview", "oracle_bin_dir", "disc_dir", "update_dir", "seeds_dir"):
        setattr(args, field, getattr(args, field).resolve())
    timelines = {p.resolve(): tl for p, tl in evidence.configured(evidence.ROOT).values()}
    timeline = timelines.get(args.timeline)
    if not timeline or timeline["events"][-1]["action"] != "release":
        parser.error("select an existing configured timeline with a final release")
    args.out.mkdir(parents=True, exist_ok=False)
    seed = timeline["seed"]
    identity = evidence.manifest(args.timeline, timeline, evidence.seed_identity(args.seeds_dir, seed),
                                 evidence.build_identity(args))
    capture = runpy.run_path(str(Path(__file__).with_name("compare-live-session.py")))
    observed = dict(timeline, duration_s=timeline["duration_s"] + args.coast)
    record = {"diagnostic_only": True, "manifest": identity, "coast_s": args.coast, "runs": {}}
    if args.generated:
        generated = args.generated.resolve(strict=True)
        stamp = evidence.parse_json((generated / "codegen.stamp").read_bytes())["fingerprint"]
        if (not stamp or stamp != (generated / "codegen.build.stamp").read_text().splitlines()[0]
                or evidence.file_digest(generated.parents[2] / "out/build/win-amd64-release/lavender_shift.exe")
                != identity["build"]["oracle_sha256"]):
            parser.error("Selected executable and Lavender generation/build disagree")
        record["codegen_fingerprint"] = stamp
    pad = capture["OraclePadBridge"]()
    try:
        for side in ("oracle", "shift"):
            if args.side not in ("both", side):
                continue
            work = args.out / side
            env = dict(os.environ)
            if side == "oracle":
                user = work / "user"
                capture["prepare_oracle_user_dir"](seed, user, args.seeds_dir)
                cwd = args.oracle_bin_dir
                cmd = [str(cwd / "lavender_shift.exe"), f"--game_data_root={args.disc_dir}",
                       f"--update_data_root={args.update_dir}", f"--user_data_root={user}",
                       f"--lavender_oracle_trace={work / 'oracle_trace.jsonl'}", "--xex_apply_patches=true",
                       "--gpu_backend=vulkan", "--xam_xstudio_request_unsupported=true",
                       "--gpu_read_pointer_publish_dwords=1024", "--input_backend=xinput"]
            else:
                state = capture["prepare_shift_state_dir"](seed, work / "user", args.seeds_dir)
                cwd = evidence.ROOT
                env.update(SHIFT_STATE_ROOT=str(state), SHIFT_ORACLE_PAD=r"Local\FH2OraclePad",
                           SHIFT_RACE_INCIDENTS=str(work / "race.csv"), SHIFT_STREAM_TRACE=str(work / "stream.csv"),
                           SHIFT_COLLISION_TRACE=str(work / "collision.jsonl"))
                cmd = [str(args.carview), "--game", "fh2", "--game-dir", str(args.disc_dir), "--tu",
                       str(args.update_dir), "--size", "x".join(map(str, timeline["resolution"])),
                       "--no-fullscreen", "--no-settings", "--state-root", str(state),
                       "--skip-intro-movies" if timeline["skip_intro_movies"] else "--no-skip-intro-movies",
                       "--physics-jsonl", str(work / "shift_telemetry.jsonl")]
            meta = capture["drive_live_process"](side, cmd, cwd, env, observed, work, None, pad, record_video=False)
            record["runs"][side] = meta
            (args.out / "diagnostic.json").write_text(json.dumps(record, indent=2, allow_nan=False), encoding="utf-8")
            if not evidence.clock_valid(evidence.clock_record(meta), timeline):
                raise SystemExit(f"{side}: capture, input timing or shutdown invalid")
    finally:
        pad.close()


if __name__ == "__main__":
    main()
