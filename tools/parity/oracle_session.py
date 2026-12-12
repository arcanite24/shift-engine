"""Interactive, isolated Lavender diagnostics. Ordinary controller input only. Never publishes a parity run."""
import argparse
import ctypes
import json
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import time

import live_evidence as ev
from xpad_inputs import encode_button_mask, parse_json


def profile_files(folder):
    return {p.relative_to(folder).as_posix(): ev.file_digest(p)
            for d in folder.iterdir() if d.is_dir() and len(d.name) == 16 and all(
                c in "0123456789abcdefABCDEF" for c in d.name)
            for p in d.rglob("*") if p.is_file()}


def clone_profile(folder, user, config):
    if folder == user or folder in user.parents:
        raise ValueError("Use a distinct run folder outside the source")
    before = profile_files(folder)
    if not any(k.endswith("/ForzaProfile/PlayerDatabase") for k in before):
        raise ValueError("No saved player database")
    user.mkdir(parents=True, exist_ok=False)
    for name in before:
        dest = user / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(folder / name, dest)
    if profile_files(user) != before:
        raise ValueError("Snapshot changed during copy")
    (user / "config").mkdir()
    (user / "config/lavender_shift.toml").write_text(config, encoding="utf8")
    return before


def latest(path):
    with path.open("rb") as src:
        src.seek(max(0, path.stat().st_size - 131072))
        for line in reversed(src.readlines()):
            if line.endswith(b"\n") and line.startswith(b'{"event":"sim_tick"'):
                return parse_json(line)
    return None


def parse_input(token):
    data = {}
    if token == "-":
        return data
    for part in token.split("+"):
        if "=" not in part:
            data["buttons"] = data.get("buttons", 0) | encode_button_mask([part])
            continue
        name, value = part.lower().split("=")
        if name not in ("lx", "ly", "rx", "ry", "rt", "lt") or name in data:
            raise ValueError("Expected a single value per axis")
        lo, hi = (0, 255) if name in ("rt", "lt") else (-32768, 32767)
        if not lo <= int(value) <= hi:
            raise ValueError("Invalid controller axis")
        data[name] = int(value)
    return data


def sequence(text):
    steps = []
    for token in text.split():
        state, _, duration = token.partition(":")
        hold = float(duration or "0.16")
        if not 0 < hold <= 60:
            raise ValueError("Invalid hold duration")
        steps.append((parse_input(state), hold))
    return steps


class Session:
    def __init__(self, work, live, proc, pad, stream):
        self.work, self.live, self.proc, self.pad, self.stream = work, live, proc, pad, stream
        self.trace = work / "oracle_trace.jsonl"
        self.shots = 0

    def write(self, **data):
        self.pad.write(**data)
        print(json.dumps(dict(qpc_ns=time.perf_counter_ns(), state=data)), file=self.stream, flush=True)

    def capture(self):
        self.shots += 1
        name = f"view-{self.shots:03}.png"
        meta = self.live["capture_window_png"](self.proc.pid, self.work / name, target_size=(960, 540))
        row = latest(self.trace) if self.trace.exists() else None
        print(name, meta["ok"], flush=True)
        if row:
            p = row.get("player") or {}
            print(row["mode"], row["car_count"], row["step"], row["credits"], p.get("pos_local"),
                  p.get("fwd"), p.get("speed_mps"), flush=True)

    def command(self, text):
        try:
            if text.startswith("drive "):
                driver = Path(__file__).with_name("oracle_drive.py")
                if not driver.exists():
                    raise ValueError("Controller module unavailable")
                print(json.dumps(dict(driver_sha256=ev.file_digest(driver), request=text)), file=self.stream, flush=True)
                runpy.run_path(str(driver))["drive"](self, text.split()[1:])
            else:
                for state, seconds in sequence(text):
                    self.write(**state)
                    time.sleep(seconds)
                    self.write()
                    time.sleep(0.15)
        finally:
            self.write()
        self.capture()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    ev.add_paths(parser)
    parser.add_argument("out", type=Path)
    parser.add_argument("--profile", type=Path, required=True)
    args = parser.parse_args()
    live = runpy.run_path(str(Path(__file__).with_name("compare-live-session.py")))
    root = args.out.resolve()
    profile = args.profile.resolve(strict=True)
    work = root / "oracle"
    user = work / "user"
    binary = args.oracle_bin_dir.resolve()
    build = ev.build_identity(args)
    root.mkdir(parents=True, exist_ok=False)
    before = clone_profile(profile, user, live["CLEAN_ORACLE_TOML"])
    cmd = [str(binary / "lavender_shift.exe"), f"--game_data_root={args.disc_dir.resolve()}",
           f"--update_data_root={args.update_dir.resolve()}", f"--user_data_root={user}",
           f"--lavender_oracle_trace={work / 'oracle_trace.jsonl'}", "--xex_apply_patches=true",
           "--gpu_backend=vulkan", "--xam_xstudio_request_unsupported=true",
           "--gpu_read_pointer_publish_dwords=1024", "--input_backend=xinput"]
    meta = dict(cmd=cmd, exit_code=None, crashed=True)
    manifest = dict(build=build, seed_sha256=ev.digest(before), controller_sha256=ev.file_digest(Path(__file__)),
                    config_sha256=ev.file_digest(user / "config/lavender_shift.toml"))
    record = dict(diagnostic_only=True, interactive=True, manifest=manifest, runs={"oracle": meta})
    commands = root / "controller.jsonl"
    tag = r"Local\FH2OraclePad"
    if ctypes.windll.kernel32.OpenFileMappingW(4, False, tag):
        raise RuntimeError("Oracle controller is already in use")
    pad = live["OraclePadBridge"](tag)
    try:
        with (work / "stdout.log").open("wb") as log, commands.open("x") as stream:
            proc = subprocess.Popen(cmd, cwd=binary, stdout=log, stderr=subprocess.STDOUT)
            session = Session(work, live, proc, pad, stream)
            meta["pid"] = proc.pid
            try:
                until = time.monotonic() + 100
                while proc.poll() is None and time.monotonic() < until:
                    image, _ = live["capture_window_image"](proc.pid, (160, 90))
                    if image and image.convert("L").getextrema()[1] > 30:
                        meta["first_frame_qpc_ns"] = time.perf_counter_ns()
                        break
                    time.sleep(0.1)
                if "first_frame_qpc_ns" not in meta:
                    raise RuntimeError("No visible oracle window")
                meta["timeline_zero_qpc_ns"] = time.perf_counter_ns()
                session.capture()
                for line in sys.stdin:
                    if line.strip() == "quit" or proc.poll() is not None:
                        break
                    try:
                        session.command(line.strip())
                    except (OSError, ValueError, KeyError, RuntimeError) as e:
                        print(str(e), flush=True)
            finally:
                pad.reset()
                info = live["find_main_hwnd"](proc.pid)
                if info and proc.poll() is None:
                    ctypes.windll.user32.PostMessageW(ctypes.c_void_p(info[0]), 0x0010, 0, 0)
                    try:
                        meta["exit_code"] = proc.wait(timeout=20)
                        meta["crashed"] = proc.returncode != 0
                    except subprocess.TimeoutExpired:
                        meta["shutdown_error"] = "No clean exit"
                live["_terminate_proc"](proc)
    finally:
        pad.close()
        record["original_unchanged"] = profile_files(profile) == before
        record["saved_sha256"] = ev.digest(profile_files(user))
        record["controller_log_sha256"] = ev.file_digest(commands)
        trace = work / "oracle_trace.jsonl"
        if trace.exists():
            record["trace_sha256"] = ev.file_digest(trace)
        (root / "diagnostic.json").write_text(json.dumps(record, indent=2), encoding="utf8")
    return int(meta["crashed"] or not record["original_unchanged"])


if __name__ == "__main__":
    sys.exit(main())
