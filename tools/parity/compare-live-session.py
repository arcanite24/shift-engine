#!/usr/bin/env python3
"""Real Oracle-vs-Shift Side-by-Side Live Session Parity Harness (Wave 1 / Phase 2).

Drives BOTH the live recomp oracle (`lavender_shift.exe` via `xinput1_4.dll`) and
live windowed `carview.exe` (via `SHIFT_ORACLE_PAD=1`) with the exact same
timestamped Xbox 360 XInput timeline (`.xpad.json`) over `Local\\FH2OraclePad`,
recording synchronized 1280x720 checkpoint PNGs, continuous MP4 video (with ffmpeg),
per-PID WASAPI WAV audio, live Shift JSONL telemetry, and post-run save diffs.

Produces an interactive side-by-side `report.html` (Oracle | Shift | Pixel Diff
Heatmap filmstrip + playable Oracle vs Shift WAV players) and `session_parity.json`.

Usage:
  python tools/parity/compare-live-session.py --self-test
  python tools/parity/compare-live-session.py --timeline config/parity/slice0_cold_boot.xpad.json
  python tools/parity/compare-live-session.py --timeline config/parity/slice0_cold_boot.xpad.json --record-slice
"""
from __future__ import annotations

import argparse
import ctypes
import html
import importlib.util
import json
import mmap
import os
import queue
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[2]

# Standard Xbox 360 XInput wButtons bitmask (matches xinput_shim.cpp and oracle_pad_source.cpp).
XINPUT_BUTTONS: dict[str, int] = {
    "DPAD_UP": 0x0001,
    "UP": 0x0001,
    "DPAD_DOWN": 0x0002,
    "DOWN": 0x0002,
    "DPAD_LEFT": 0x0004,
    "LEFT": 0x0004,
    "DPAD_RIGHT": 0x0008,
    "RIGHT": 0x0008,
    "START": 0x0010,
    "BACK": 0x0020,
    "VIEW": 0x0020,
    "LS": 0x0040,
    "RS": 0x0080,
    "LB": 0x0100,
    "RB": 0x0200,
    "A": 0x1000,
    "B": 0x2000,
    "X": 0x4000,
    "Y": 0x8000,
}

ALLOWED_ACTIONS = {"tap", "hold", "release", "set"}
FORBIDDEN_VERBS = {"jump_stage", "trigger_event", "teleport", "fake_finish", "cheat"}

GUARDRAILS_PATH = ROOT / "config" / "parity-guardrails.json"
DEFAULT_STRICT_PARITY_FLOORS: dict[str, float] = {
    "min_mean_ms_ssim": 0.75,
    "max_mean_delta_e00": 10.0,
    "max_lufs_delta_db": 3.0,
    "min_audio_envelope_corr": 0.70,
    "max_audio_octave_delta_db": 6.0,
}


def load_strict_parity_floors() -> dict[str, float]:
    floors = dict(DEFAULT_STRICT_PARITY_FLOORS)
    if GUARDRAILS_PATH.is_file():
        try:
            doc = json.loads(GUARDRAILS_PATH.read_text(encoding="utf-8"))
            raw = doc.get("strict_parity_floors") or {}
            if isinstance(raw, dict):
                for k, default_v in DEFAULT_STRICT_PARITY_FLOORS.items():
                    if k in raw:
                        floors[k] = float(raw[k])
        except Exception:
            pass
    return floors

CLEAN_ORACLE_TOML = """draw_resolution_scale_x = 1
draw_resolution_scale_y = 1
fh1_msaa_single_sample = false
fh1_msaa_2x = false
force_trilinear_filtering = false
disable_bloom = false
disable_motion_blur = false
disable_depth_of_field = false
present_effect = "none"
present_frame_generation = "none"
vsync = false
lavender_frame_rate = "60"
swap_post_effect = "none"
lavender_cheat_no_catch_up = false
lavender_cheat_any_car_events = false
enabled_mods = ""
"""


def _load_sibling_module(name: str, filename: str) -> Any:
    path = Path(__file__).resolve().parent / filename
    spec = importlib.util.spec_from_file_location(name, path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Failed to load {path}")
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


def encode_button_mask(buttons: list[str] | int | None) -> int:
    if buttons is None:
        return 0
    if isinstance(buttons, int):
        return int(buttons) & 0xFFFF
    mask = 0
    for b in buttons:
        key = str(b).strip().upper()
        if key not in XINPUT_BUTTONS:
            raise ValueError(f"Unknown XInput button '{b}'")
        mask |= XINPUT_BUTTONS[key]
    return mask


def load_and_validate_timeline(path: Path) -> dict[str, Any]:
    raw = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(raw, dict):
        raise ValueError("Timeline JSON root must be an object")
    for key in ("slice_id", "game", "duration_s", "events", "checkpoints"):
        if key not in raw:
            raise ValueError(f"Timeline missing required key '{key}'")

    events = raw["events"]
    if not isinstance(events, list):
        raise ValueError("Timeline 'events' must be a list")
    for idx, ev in enumerate(events):
        if not isinstance(ev, dict):
            raise ValueError(f"Event[{idx}] must be an object")
        act = str(ev.get("action", "")).strip().lower()
        if act in FORBIDDEN_VERBS or any(k in FORBIDDEN_VERBS for k in ev.keys()):
            raise ValueError(f"Event[{idx}] uses forbidden self-faking verb '{act}'; only real XInput actions allowed")
        if act not in ALLOWED_ACTIONS:
            raise ValueError(f"Event[{idx}] invalid action '{act}' (allowed: {sorted(ALLOWED_ACTIONS)})")
        if float(ev.get("t_s", -1.0)) < 0.0:
            raise ValueError(f"Event[{idx}] must have non-negative t_s")
        encode_button_mask(ev.get("buttons", []))

    checkpoints = raw["checkpoints"]
    if not isinstance(checkpoints, list) or not checkpoints:
        raise ValueError("Timeline 'checkpoints' must be a non-empty list")
    seen_ids: set[str] = set()
    for idx, cp in enumerate(checkpoints):
        cid = str(cp.get("id", "")).strip()
        if not cid or cid in seen_ids:
            raise ValueError(f"Checkpoint[{idx}] missing or duplicate id '{cid}'")
        seen_ids.add(cid)
        if float(cp.get("t_s", -1.0)) < 0.0:
            raise ValueError(f"Checkpoint[{idx}] must have non-negative t_s")

    return raw


def expand_xpad_schedule(events: list[dict[str, Any]]) -> list[tuple[float, dict[str, int]]]:
    """Expand high-level tap/hold/release/set events into ordered (t_s, pad_state) transitions."""
    transitions: list[tuple[float, str, dict[str, int]]] = []
    for ev in events:
        t = float(ev["t_s"])
        act = str(ev["action"]).strip().lower()
        mask = encode_button_mask(ev.get("buttons", []))
        state = {
            "buttons": mask,
            "lt": max(0, min(255, int(ev.get("lt", 0)))),
            "rt": max(0, min(255, int(ev.get("rt", 0)))),
            "lx": max(-32768, min(32767, int(ev.get("lx", 0)))),
            "ly": max(-32768, min(32767, int(ev.get("ly", 0)))),
            "rx": max(-32768, min(32767, int(ev.get("rx", 0)))),
            "ry": max(-32768, min(32767, int(ev.get("ry", 0)))),
        }
        if act == "tap":
            hold_s = max(0.05, float(ev.get("hold_s", 0.12)))
            transitions.append((t, "press", state))
            transitions.append((t + hold_s, "release_mask", {"buttons": mask}))
        elif act == "hold":
            transitions.append((t, "press", state))
        elif act == "release":
            if mask:
                transitions.append((t, "release_mask", {"buttons": mask}))
            else:
                transitions.append((t, "clear", {}))
        elif act == "set":
            transitions.append((t, "set", state))

    transitions.sort(key=lambda item: item[0])
    cur = {"buttons": 0, "lt": 0, "rt": 0, "lx": 0, "ly": 0, "rx": 0, "ry": 0}
    out: list[tuple[float, dict[str, int]]] = []
    for t, kind, payload in transitions:
        if kind == "press":
            cur = dict(cur)
            cur["buttons"] |= payload["buttons"]
            for k in ("lt", "rt", "lx", "ly", "rx", "ry"):
                if payload[k] != 0:
                    cur[k] = payload[k]
        elif kind == "release_mask":
            cur = dict(cur)
            cur["buttons"] &= ~payload["buttons"]
        elif kind == "clear":
            cur = {"buttons": 0, "lt": 0, "rt": 0, "lx": 0, "ly": 0, "rx": 0, "ry": 0}
        elif kind == "set":
            cur = dict(payload)
        out.append((t, dict(cur)))
    return out


class OraclePadBridge:
    """Writes the 16-byte PadFileState struct to `Local\\FH2OraclePad`."""

    def __init__(self, tagname: str = "Local\\FH2OraclePad") -> None:
        self.tagname = tagname
        self.shm = mmap.mmap(-1, 64, tagname=tagname)
        self._lock = threading.Lock()
        self.seq = 0
        self.reset()

    def write(self, buttons: int = 0, lt: int = 0, rt: int = 0, lx: int = 0, ly: int = 0, rx: int = 0, ry: int = 0) -> None:
        with self._lock:
            self.seq += 1
            self.shm.seek(0)
            self.shm.write(struct.pack("<IHBBhhhh", self.seq, buttons & 0xFFFF, lt & 0xFF, rt & 0xFF, lx, ly, rx, ry))

    def reset(self) -> None:
        self.write()

    def close(self) -> None:
        try:
            self.reset()
        finally:
            self.shm.close()


# ---- Windows live window capture helpers ----
if os.name == "nt":
    _u32 = ctypes.windll.user32
    _gdi32 = ctypes.windll.gdi32
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(2)
    except Exception:
        try:
            _u32.SetProcessDPIAware()
        except Exception:
            pass

    class _RECT(ctypes.Structure):
        _fields_ = [("left", ctypes.c_long), ("top", ctypes.c_long), ("right", ctypes.c_long), ("bottom", ctypes.c_long)]

    class _POINT(ctypes.Structure):
        _fields_ = [("x", ctypes.c_long), ("y", ctypes.c_long)]

    class _BITMAPINFOHEADER(ctypes.Structure):
        _fields_ = [
            ("biSize", ctypes.c_uint32),
            ("biWidth", ctypes.c_long),
            ("biHeight", ctypes.c_long),
            ("biPlanes", ctypes.c_uint16),
            ("biBitCount", ctypes.c_uint16),
            ("biCompression", ctypes.c_uint32),
            ("biSizeImage", ctypes.c_uint32),
            ("biXPelsPerMeter", ctypes.c_long),
            ("biYPelsPerMeter", ctypes.c_long),
            ("biClrUsed", ctypes.c_uint32),
            ("biClrImportant", ctypes.c_uint32),
        ]


def find_main_hwnd(pid: int) -> tuple[int, int, int] | None:
    if os.name != "nt":
        return None
    found: list[tuple[int, int, int]] = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
    def _cb(hwnd, _lp):
        p = ctypes.c_uint32(0)
        _u32.GetWindowThreadProcessId(hwnd, ctypes.byref(p))
        if p.value == pid and _u32.IsWindowVisible(hwnd):
            rc = _RECT()
            _u32.GetClientRect(hwnd, ctypes.byref(rc))
            w, h = rc.right - rc.left, rc.bottom - rc.top
            if w >= 640 and h >= 480:
                found.append((int(hwnd), int(w), int(h)))
        return True

    _u32.EnumWindows(_cb, 0)
    return found[0] if found else None


def capture_window_image(
    pid: int, target_size: tuple[int, int], *, resampling: Any = None
) -> tuple[Any, dict[str, Any]]:
    """Capture RGB pixels; checkpoints opt into LANCZOS instead of video's BILINEAR."""
    from PIL import Image

    info = find_main_hwnd(pid)
    if not info:
        return None, {"ok": False, "error": f"No visible main HWND for pid {pid}"}
    hwnd, cw, ch = info
    wr = _RECT()
    _u32.GetWindowRect(hwnd, ctypes.byref(wr))
    ww = max(cw, int(wr.right - wr.left))
    wh = max(ch, int(wr.bottom - wr.top))
    pt = _POINT(0, 0)
    _u32.ClientToScreen(hwnd, ctypes.byref(pt))
    dx = max(0, int(pt.x - wr.left))
    dy = max(0, int(pt.y - wr.top))

    hdc_win = _u32.GetWindowDC(hwnd)
    hdc_mem = _gdi32.CreateCompatibleDC(hdc_win)
    hbmp = _gdi32.CreateCompatibleBitmap(hdc_win, ww, wh)
    old = _gdi32.SelectObject(hdc_mem, hbmp)
    # PW_RENDERFULLCONTENT (2) captures Vulkan/DXGI swapchain surfaces reliably;
    # we then crop to the exact client rectangle so window chrome never contaminates diffs.
    _u32.PrintWindow(hwnd, hdc_mem, 2)
    bmi = _BITMAPINFOHEADER()
    bmi.biSize = ctypes.sizeof(_BITMAPINFOHEADER)
    bmi.biWidth = ww
    bmi.biHeight = -wh
    bmi.biPlanes = 1
    bmi.biBitCount = 32
    bmi.biCompression = 0
    buf = ctypes.create_string_buffer(ww * wh * 4)
    _gdi32.GetDIBits(hdc_mem, hbmp, 0, wh, buf, ctypes.byref(bmi), 0)
    _gdi32.SelectObject(hdc_mem, old)
    _gdi32.DeleteObject(hbmp)
    _gdi32.DeleteDC(hdc_mem)
    _u32.ReleaseDC(hwnd, hdc_win)

    img = Image.frombuffer("RGBA", (ww, wh), buf.raw, "raw", "BGRA", 0, 1).convert("RGB")
    if dx + cw <= ww and dy + ch <= wh and (cw < ww or ch < wh):
        img = img.crop((dx, dy, dx + cw, dy + ch))
    if img.size != target_size:
        img = img.resize(target_size, Image.Resampling.BILINEAR if resampling is None else resampling)
    return img, {"ok": True, "captured_size": [cw, ch], "saved_size": list(target_size)}


def capture_window_png(pid: int, out_png: Path, target_size: tuple[int, int] = (1280, 720)) -> dict[str, Any]:
    from PIL import Image

    img, meta = capture_window_image(pid, target_size, resampling=Image.Resampling.LANCZOS)
    if img is None:
        return meta
    out_png.parent.mkdir(parents=True, exist_ok=True)
    img.save(out_png)
    return {**meta, "path": str(out_png)}


class LiveVideoRecorder:
    """Encode on a worker so a full ffmpeg pipe cannot delay XInput/checkpoints."""

    def __init__(self, out_mp4: Path, fps: int = 15, size: tuple[int, int] = (640, 360)) -> None:
        ffmpeg = shutil.which("ffmpeg")
        if not ffmpeg:
            raise FileNotFoundError("ffmpeg is not on PATH")
        if fps <= 0 or any(n <= 0 or n % 2 for n in size):
            raise ValueError("Video requires positive fps and positive even dimensions")
        self.size = size
        self.frames = 0
        self.frame_slots = 0
        self.error: str | None = None
        self.pending: queue.Queue[tuple[int, bytes]] = queue.Queue(maxsize=2)
        self.stopping = threading.Event()
        out_mp4.parent.mkdir(parents=True, exist_ok=True)
        self.proc = subprocess.Popen(
            [ffmpeg, "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{size[0]}x{size[1]}",
             "-r", str(fps), "-i", "-", "-c:v", "libx264", "-preset", "ultrafast", "-crf", "24",
             "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(out_mp4)],
            stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        self.worker = threading.Thread(target=self._encode, daemon=True)
        self.worker.start()

    def write(self, image: Any, frame_index: int | None = None) -> None:
        if self.stopping.is_set() or self.error:
            return
        if image.size != self.size:
            raise ValueError(f"Expected video frame size {self.size}, got {image.size}")
        index = self.frame_slots if frame_index is None else frame_index
        self.frame_slots = max(self.frame_slots, index + 1)
        try:
            self.pending.put_nowait((index, image.convert("RGB").tobytes()))
        except queue.Full:
            pass  # The worker repeats the preceding frame to preserve elapsed time.

    def _encode(self) -> None:
        previous = bytes(self.size[0] * self.size[1] * 3)
        try:
            while not self.stopping.is_set() or not self.pending.empty():
                try:
                    index, data = self.pending.get(timeout=0.1)
                except queue.Empty:
                    continue
                while self.frames < index:
                    self.proc.stdin.write(previous)
                    self.frames += 1
                self.proc.stdin.write(data)
                self.frames += 1
                previous = data
            while self.frames < self.frame_slots:
                self.proc.stdin.write(previous)
                self.frames += 1
        except (OSError, ValueError) as exc:
            self.error = str(exc)
        finally:
            try:
                self.proc.stdin.close()
            except OSError as exc:
                self.error = str(exc)

    def close(self) -> None:
        self.stopping.set()
        self.worker.join(timeout=15.0)
        try:
            self.proc.wait(timeout=15.0)
        except subprocess.TimeoutExpired:
            self.error = "ffmpeg did not finish recording"
            _terminate_proc(self.proc)
        self.worker.join(timeout=2.0)
        if self.proc.returncode:
            self.error = f"ffmpeg exited with code {self.proc.returncode}"


def stitch_side_by_side_video(
    oracle_mp4: Path, shift_mp4: Path, out_mp4: Path, audio_wav: Path | None = None
) -> Path | None:
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg or not oracle_mp4.is_file() or not shift_mp4.is_file():
        return None
    out_mp4.parent.mkdir(parents=True, exist_ok=True)
    cmd = [ffmpeg, "-y", "-i", str(oracle_mp4), "-i", str(shift_mp4)]
    has_audio = audio_wav is not None and audio_wav.is_file() and audio_wav.stat().st_size > 44
    if has_audio:
        cmd += ["-i", str(audio_wav)]
    # Pure hstack avoids drawtext/font dependencies on Windows. Each stream starts at t=0.
    cmd += ["-filter_complex", "[0:v]setpts=PTS-STARTPTS[o];[1:v]setpts=PTS-STARTPTS[s];"
            "[o][s]hstack=inputs=2:shortest=1[v]", "-map", "[v]"]
    if has_audio:
        cmd += ["-map", "2:a:0", "-c:a", "aac", "-b:a", "128k"]
    cmd += ["-c:v", "libx264", "-preset", "ultrafast", "-crf", "24", "-pix_fmt", "yuv420p",
            "-movflags", "+faststart", "-shortest", str(out_mp4)]
    try:
        result = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=300)
    except (OSError, subprocess.TimeoutExpired) as exc:
        print(f"[video] stitching failed: {exc}", file=sys.stderr)
        return None
    if result.returncode or not out_mp4.is_file() or out_mp4.stat().st_size == 0:
        print(f"[video] stitching failed: {result.stderr.decode(errors='replace')[-2000:]}", file=sys.stderr)
        return None
    return out_mp4


def measure_image_luma(path: Path) -> float:
    import numpy as np
    from PIL import Image

    arr = np.asarray(Image.open(path).convert("RGB"), dtype=np.float32)
    luma = 0.2126 * arr[:, :, 0] + 0.7152 * arr[:, :, 1] + 0.0722 * arr[:, :, 2]
    return float(np.mean(luma))


def measure_wav_stats(wav_path: Path, diff_audio_mod: Any) -> dict[str, Any]:
    if not wav_path.is_file() or wav_path.stat().st_size <= 44:
        return {"exists": False, "duration_s": 0.0, "rms_db": -120.0, "lufs": -70.0, "silent": True}
    sr, samples = diff_audio_mod.read_wav_multichannel(wav_path)
    dur = float(len(samples)) / float(max(1, sr))
    rms = float(diff_audio_mod.rms_db_1d(samples))
    lufs = float(diff_audio_mod.integrated_lufs(sr, samples))
    return {
        "exists": True,
        "sample_rate": int(sr),
        "frames": len(samples),
        "channels": int(samples.shape[1]) if samples.ndim == 2 else 1,
        "duration_s": round(dur, 3),
        "rms_db": round(rms, 2),
        "lufs": round(lufs, 2),
        "silent": rms < -65.0 or dur < 0.25,
    }


def _terminate_proc(proc: subprocess.Popen[Any]) -> None:
    if proc.poll() is not None:
        return
    try:
        proc.terminate()
        proc.wait(timeout=4.0)
    except Exception:
        try:
            proc.kill()
            proc.wait(timeout=2.0)
        except Exception:
            pass


def drive_live_process(
    label: str,
    cmd: list[str],
    cwd: Path,
    env: dict[str, str],
    timeline: dict[str, Any],
    out_dir: Path,
    wasapi_exe: Path | None,
    pad: OraclePadBridge,
    window_timeout_s: float = 45.0,
    record_video: bool = True,
    video_fps: int = 15,
) -> dict[str, Any]:
    """Launch a live window, drive XInput, and capture PNGs, optional MP4, and WASAPI WAV."""
    if video_fps <= 0:
        raise ValueError("video_fps must be positive")
    out_dir.mkdir(parents=True, exist_ok=True)
    log_path = out_dir / f"{label}_stdout.log"
    wav_path = out_dir / f"{label}_audio.wav"
    wav_path.unlink(missing_ok=True)
    wav_path.with_suffix('.wav.clock.csv').unlink(missing_ok=True)
    res_wh = (int(timeline.get("resolution", [1280, 720])[0]), int(timeline.get("resolution", [1280, 720])[1]))
    duration_s = float(timeline["duration_s"])
    audio_s = float(timeline.get("audio_capture_s", max(2.0, duration_s - 2.0)))

    schedule = expand_xpad_schedule(timeline["events"])
    checkpoints = sorted(timeline["checkpoints"], key=lambda c: float(c["t_s"]))

    pad.reset()
    log_fp = log_path.open("wb")
    proc = subprocess.Popen(cmd, cwd=str(cwd), env=env, stdout=log_fp, stderr=subprocess.STDOUT)
    wasapi_proc: subprocess.Popen[Any] | None = None
    video: LiveVideoRecorder | None = None
    pad_stop = threading.Event()
    pad_thread: threading.Thread | None = None
    video_path = out_dir / f"{label}.mp4"
    meta: dict[str, Any] = {
        "label": label,
        "pid": proc.pid,
        "cmd": cmd,
        "crashed": False,
        "exit_code": None,
        "window_boot_s": None,
        "checkpoints": {},
        "wav_path": str(wav_path),
        "log_path": str(log_path),
        "video_path": None,
        "video_frames": 0,
    }

    try:
        # 1. Wait for visible main window (aligns t=0 across Oracle and Shift).
        t_launch = time.perf_counter()
        hwnd_info = None
        while time.perf_counter() - t_launch < window_timeout_s:
            if proc.poll() is not None:
                meta["crashed"] = True
                meta["exit_code"] = proc.returncode
                meta["error"] = f"{label} exited prematurely during boot (rc={proc.returncode})"
                return meta
            hwnd_info = find_main_hwnd(proc.pid)
            if hwnd_info is not None:
                break
            time.sleep(0.10)

        if hwnd_info is None:
            meta["crashed"] = True
            meta["error"] = f"{label} timed out after {window_timeout_s:.1f}s waiting for main window"
            return meta

        meta["window_boot_s"] = round(time.perf_counter() - t_launch, 2)
        print(f"[{label}] main window ready in {meta['window_boot_s']:.2f}s (pid={proc.pid}, size={hwnd_info[1]}x{hwnd_info[2]})", flush=True)

        # 1b. Wait for the first non-black presented frame so t=0 aligns across Oracle and Shift
        # regardless of whether a process opens its window before or after boot asset loading.
        probe_png = out_dir / "_boot_probe.png"
        t_first_wait = time.perf_counter()
        while time.perf_counter() - t_launch < window_timeout_s:
            if proc.poll() is not None:
                meta["crashed"] = True
                meta["exit_code"] = proc.returncode
                meta["error"] = f"{label} exited while waiting for first rendered frame (rc={proc.returncode})"
                return meta
            cap0 = capture_window_png(proc.pid, probe_png, target_size=(320, 180))
            if cap0.get("ok") and measure_image_luma(probe_png) >= 25.0:
                break
            time.sleep(0.05)
        try:
            probe_png.unlink(missing_ok=True)
        except Exception:
            pass
        meta["first_frame_wait_s"] = round(time.perf_counter() - t_first_wait, 2)
        print(f"[{label}] first non-black frame presented after +{meta['first_frame_wait_s']:.2f}s", flush=True)

        if record_video and shutil.which("ffmpeg"):
            try:
                video = LiveVideoRecorder(video_path, fps=video_fps)
            except OSError as exc:
                meta["video_error"] = str(exc)

        # 2. Start continuous per-PID WASAPI loopback capture at t=0.
        if wasapi_exe and wasapi_exe.is_file():
            wasapi_proc = subprocess.Popen(
                [str(wasapi_exe), str(proc.pid), f"{audio_s:.2f}", str(wav_path)],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )

        # 3. Drive synchronized XInput schedule (dedicated 200 Hz thread so 4K
        #    PrintWindow captures never stall tap durations) & capture checkpoints.
        meta["timeline_zero_qpc_ns"] = time.perf_counter_ns()
        t0 = meta["timeline_zero_qpc_ns"] / 1_000_000_000
        meta["t0_since_launch_s"] = round(t0 - t_launch, 3)

        def _pump_pad() -> None:
            ev_idx = 0
            while ev_idx < len(schedule) and not pad_stop.is_set():
                now_p = time.perf_counter() - t0
                while ev_idx < len(schedule) and schedule[ev_idx][0] <= now_p:
                    st = schedule[ev_idx][1]
                    pad.write(
                        buttons=st["buttons"],
                        lt=st["lt"],
                        rt=st["rt"],
                        lx=st["lx"],
                        ly=st["ly"],
                        rx=st["rx"],
                        ry=st["ry"],
                    )
                    ev_idx += 1
                if ev_idx >= len(schedule):
                    break
                wait_s = min(0.005, max(0.001, schedule[ev_idx][0] - (time.perf_counter() - t0)))
                pad_stop.wait(wait_s)

        pad_thread = threading.Thread(target=_pump_pad, name=f"xpad-{label}", daemon=True)
        pad_thread.start()

        cp_idx = 0
        next_video_s = 0.0
        while True:
            now = time.perf_counter() - t0
            if proc.poll() is not None:
                meta["crashed"] = True
                meta["exit_code"] = proc.returncode
                meta["error"] = f"{label} exited at t={now:.2f}s before duration={duration_s:.1f}s (rc={proc.returncode})"
                break

            while cp_idx < len(checkpoints) and float(checkpoints[cp_idx]["t_s"]) <= now:
                cp = checkpoints[cp_idx]
                cid = str(cp["id"])
                png_path = out_dir / f"{cid}.png"
                cap = capture_window_png(proc.pid, png_path, target_size=res_wh)
                cap["t_actual_s"] = round(now, 3)
                cap["t_target_s"] = float(cp["t_s"])
                if cap.get("ok"):
                    cap["mean_luma"] = round(measure_image_luma(png_path), 2)
                meta["checkpoints"][cid] = cap
                print(
                    f"[{label}] cp {cid} @ t={now:.2f}s ok={cap.get('ok')} luma={cap.get('mean_luma')}",
                    flush=True,
                )
                cp_idx += 1

            if now >= duration_s and cp_idx >= len(checkpoints):
                break
            video_now = time.perf_counter() - t0
            if video is not None and video_now >= next_video_s:
                frame_index = int(video_now * video_fps)
                image, _ = capture_window_image(proc.pid, video.size)
                if image is not None:
                    video.write(image, frame_index)
                next_video_s = (frame_index + 1) / video_fps
            time.sleep(0.015)

        pad_stop.set()
        pad_thread.join(timeout=1.0)
        pad.reset()
        if wasapi_proc is not None:
            try:
                wasapi_proc.wait(timeout=max(5.0, audio_s + 4.0))
            except subprocess.TimeoutExpired:
                _terminate_proc(wasapi_proc)
        if label == "shift" and not meta["crashed"]:
            # SDL flushes the PCM tap only when carview leaves its event loop.
            if _u32.PostMessageW(ctypes.c_void_p(hwnd_info[0]), 0x0010, 0, 0):  # WM_CLOSE
                try:
                    meta["exit_code"] = proc.wait(timeout=15.0)
                except subprocess.TimeoutExpired:
                    meta["audio_tap_error"] = "carview did not exit after WM_CLOSE"
    finally:
        pad_stop.set()
        if pad_thread is not None:
            pad_thread.join(timeout=1.0)
        pad.reset()
        _terminate_proc(proc)
        if wasapi_proc is not None:
            _terminate_proc(wasapi_proc)
        if video is not None:
            video.close()
            meta["video_frames"] = video.frames
            if video.error:
                meta["video_error"] = video.error
            elif video.frames and video_path.is_file():
                meta["video_path"] = str(video_path)
        log_fp.close()

    return meta


def compute_live_envelope_alignment(
    o_wav: Path, s_wav: Path, diff_audio_mod: Any, win_ms: int = 20, max_lag_ms: int = 500
) -> tuple[float, int]:
    """Best 20ms RMS envelope correlation within +/-max_lag_ms to absorb live WASAPI startup jitter."""
    import numpy as np

    sr_o, oa = diff_audio_mod.read_wav_multichannel(o_wav)
    sr_s, sa = diff_audio_mod.read_wav_multichannel(s_wav)
    if sr_o != sr_s or sr_o <= 0:
        return 0.0, 0
    win = max(1, int(sr_o * win_ms / 1000))
    n = min(len(oa), len(sa)) // win
    if n < 4:
        return 0.0, 0
    ea = np.sqrt(np.mean(oa[: n * win].reshape(n, win, -1) ** 2, axis=(1, 2)))
    eb = np.sqrt(np.mean(sa[: n * win].reshape(n, win, -1) ** 2, axis=(1, 2)))
    max_k = min(n // 4, max(0, int(max_lag_ms // win_ms)))
    best_r = 0.0
    best_lag_ms = 0
    for k in range(-max_k, max_k + 1):
        a_seg = ea[max(0, k) : n + min(0, k)]
        b_seg = eb[max(0, -k) : n - max(0, k)]
        if a_seg.size < 4:
            continue
        da = a_seg - float(np.mean(a_seg))
        db = b_seg - float(np.mean(b_seg))
        den = float(np.sqrt(np.sum(da * da) * np.sum(db * db)))
        r = 0.0 if den < 1e-12 else max(0.0, min(1.0, float(np.sum(da * db)) / den))
        if r > best_r:
            best_r = r
            best_lag_ms = k * win_ms
    return round(best_r, 4), int(best_lag_ms)


def evaluate_session_comparison(
    timeline: dict[str, Any],
    oracle_meta: dict[str, Any],
    shift_meta: dict[str, Any],
    report_dir: Path,
    diff_visual_mod: Any,
    diff_audio_mod: Any,
) -> dict[str, Any]:
    """Compare synchronized Oracle vs Shift frames + WAV audio and apply hard-fail rules."""
    report_dir.mkdir(parents=True, exist_ok=True)
    gates = timeline.get("gates", {})
    hard_fails: list[str] = []

    if oracle_meta.get("crashed"):
        hard_fails.append(f"oracle_crashed: {oracle_meta.get('error', 'unknown')}")
    if shift_meta.get("crashed"):
        hard_fails.append(f"shift_crashed: {shift_meta.get('error', 'unknown')}")

    checkpoint_results: list[dict[str, Any]] = []
    ms_ssims: list[float] = []
    ssims: list[float] = []
    delta_e00s: list[float] = []

    for cp in timeline["checkpoints"]:
        cid = str(cp["id"])
        o_cp = oracle_meta.get("checkpoints", {}).get(cid, {})
        s_cp = shift_meta.get("checkpoints", {}).get(cid, {})
        o_path = Path(o_cp["path"]) if o_cp.get("ok") and o_cp.get("path") else None
        s_path = Path(s_cp["path"]) if s_cp.get("ok") and s_cp.get("path") else None
        hm_path = report_dir / f"heatmap_{cid}.png"

        row: dict[str, Any] = {
            "id": cid,
            "label": cp.get("label", cid),
            "t_s": float(cp["t_s"]),
            "oracle_png": str(o_path) if o_path else None,
            "shift_png": str(s_path) if s_path else None,
            "heatmap_png": None,
            "oracle_luma": o_cp.get("mean_luma"),
            "shift_luma": s_cp.get("mean_luma"),
            "metrics": None,
            "issues": [],
        }

        expect_non_black = bool(cp.get("expect_non_black", gates.get("require_non_black_frames", True)))
        if o_path is None or not o_path.is_file():
            row["issues"].append("oracle_frame_missing")
            hard_fails.append(f"{cid}: oracle_frame_missing")
        elif expect_non_black and float(row["oracle_luma"] or 0.0) < 2.0:
            row["issues"].append("oracle_frame_black")
            hard_fails.append(f"{cid}: oracle_frame_black (luma={row['oracle_luma']})")

        if s_path is None or not s_path.is_file():
            row["issues"].append("shift_frame_missing")
            hard_fails.append(f"{cid}: shift_frame_missing")
        elif expect_non_black and float(row["shift_luma"] or 0.0) < 2.0:
            row["issues"].append("shift_frame_black")
            hard_fails.append(f"{cid}: shift_frame_black (luma={row['shift_luma']})")

        if o_path and o_path.is_file() and s_path and s_path.is_file():
            m = diff_visual_mod.compute_pair_metrics(o_path, s_path, heatmap_out=hm_path, shot_name=cid)
            row["metrics"] = m
            if hm_path.is_file():
                row["heatmap_png"] = str(hm_path)
            if "error" not in m:
                ms_ssims.append(float(m.get("ms_ssim", 0.0)))
                ssims.append(float(m.get("ssim", 0.0)))
                delta_e00s.append(float(m.get("mean_delta_e00", 100.0)))
            else:
                row["issues"].append(str(m["error"]))
                hard_fails.append(f"{cid}: {m['error']}")

        checkpoint_results.append(row)

    mean_ms_ssim = round(sum(ms_ssims) / len(ms_ssims), 4) if ms_ssims else 0.0
    mean_ssim = round(sum(ssims) / len(ssims), 4) if ssims else 0.0
    mean_de00 = round(sum(delta_e00s) / len(delta_e00s), 2) if delta_e00s else 100.0

    # Prefer WASAPI capture. The instrumented tap uses the session clock when selected.
    o_wav = Path(oracle_meta.get("wav_path", "")) if oracle_meta.get("wav_path") else None
    s_wav = Path(shift_meta.get("wav_path", "")) if shift_meta.get("wav_path") else None
    using_tap = False
    if (s_wav is None or not s_wav.is_file() or s_wav.stat().st_size <= 44) and shift_meta.get("audio_tap_wav"):
        cand = Path(shift_meta["audio_tap_wav"])
        if cand.is_file() and cand.stat().st_size > 44:
            s_wav = cand
            using_tap = True

    o_astats = measure_wav_stats(o_wav, diff_audio_mod) if o_wav else {"exists": False, "silent": True}
    s_astats = measure_wav_stats(s_wav, diff_audio_mod) if s_wav else {"exists": False, "silent": True}
    audio_cmp: dict[str, Any] = {
        "oracle_wav": str(o_wav) if o_wav and o_wav.is_file() else None,
        "shift_wav": str(s_wav) if s_wav and s_wav.is_file() else None,
        "oracle_stats": o_astats,
        "shift_stats": s_astats,
        "pair": None,
    }
    req_audio = bool(gates.get("require_non_silent_audio", True))
    if req_audio and o_astats.get("silent", True):
        hard_fails.append(f"oracle_audio_silent_or_missing (rms={o_astats.get('rms_db')}dB)")
    if req_audio and s_astats.get("silent", True):
        hard_fails.append(f"shift_audio_silent_or_missing (rms={s_astats.get('rms_db')}dB)")

    if o_wav and o_wav.is_file() and s_wav and s_wav.is_file() and o_astats.get("exists") and s_astats.get("exists"):
        alignment = sdl_audio_windows(o_wav, s_wav, oracle_meta, shift_meta, o_astats, s_astats,
                                      diff_audio_mod) if using_tap else None
        windows = alignment[0] if alignment else (None, None)
        if using_tap and shift_meta.get("timeline_zero_qpc_ns") is not None and not alignment:
            hard_fails.append("shift_audio_tap_clock_missing_or_no_overlap")
        pair = diff_audio_mod.compare_audio_pair(
            o_wav,
            s_wav,
            probe_name=timeline["slice_id"],
            max_lufs_delta_db=float(gates.get("max_lufs_delta_db", 6.0)),
            oracle_window_s=windows[0],
            shift_window_s=windows[1],
        )
        zero_lag_env = float(pair.get("envelope_corr", 0.0))
        aligned_env, lag_ms = compute_live_envelope_alignment(o_wav, s_wav, diff_audio_mod, win_ms=20, max_lag_ms=500)
        pair["envelope_corr_zero_lag"] = round(zero_lag_env, 4)
        if not using_tap:
            pair["envelope_corr"] = max(zero_lag_env, aligned_env)
        if alignment:
            pair["tap_clock_source"] = alignment[2]
        pair["envelope_lag_ms"] = lag_ms
        audio_cmp["pair"] = pair

    # Threshold gates: separate timeline smoke gates from non-negotiable 1:1 strict floors (Q018).
    strict_floors = load_strict_parity_floors()
    smoke_gate_failures: list[str] = []
    strict_gate_failures: list[str] = []

    tl_min_ms = float(gates.get("min_mean_ms_ssim", strict_floors["min_mean_ms_ssim"]))
    tl_max_de = float(gates.get("max_mean_delta_e00", strict_floors["max_mean_delta_e00"]))
    eff_min_ms = max(tl_min_ms, strict_floors["min_mean_ms_ssim"])
    eff_max_de = min(tl_max_de, strict_floors["max_mean_delta_e00"])

    if mean_ms_ssim < tl_min_ms:
        smoke_gate_failures.append(f"visual_ms_ssim={mean_ms_ssim:.4f} < {tl_min_ms:.2f}")
    if mean_de00 > tl_max_de:
        smoke_gate_failures.append(f"visual_delta_e00={mean_de00:.2f} > {tl_max_de:.1f}")
    if mean_ms_ssim < eff_min_ms:
        strict_gate_failures.append(f"strict_visual_ms_ssim={mean_ms_ssim:.4f} < {eff_min_ms:.2f}")
    if mean_de00 > eff_max_de:
        strict_gate_failures.append(f"strict_visual_delta_e00={mean_de00:.2f} > {eff_max_de:.1f}")

    apair = audio_cmp.get("pair")
    if isinstance(apair, dict):
        d_lufs = float(apair.get("lufs_delta_db", 99.0))
        env_c = float(apair.get("envelope_corr", 0.0))
        oct_d = float(apair.get("max_oct_band_delta_db", 99.0))
        tl_max_lufs = float(gates.get("max_lufs_delta_db", strict_floors["max_lufs_delta_db"]))
        tl_min_env = float(gates.get("min_audio_envelope_corr", strict_floors["min_audio_envelope_corr"]))
        tl_max_oct = float(gates.get("max_audio_octave_delta_db", strict_floors["max_audio_octave_delta_db"]))
        eff_max_lufs = min(tl_max_lufs, strict_floors["max_lufs_delta_db"])
        eff_min_env = max(tl_min_env, strict_floors["min_audio_envelope_corr"])
        eff_max_oct = min(tl_max_oct, strict_floors["max_audio_octave_delta_db"])
        if d_lufs > tl_max_lufs:
            smoke_gate_failures.append(f"audio_lufs_delta={d_lufs:.2f}dB > {tl_max_lufs:.1f}dB")
        if env_c < tl_min_env:
            smoke_gate_failures.append(f"audio_envelope_corr={env_c:.3f} < {tl_min_env:.2f}")
        if oct_d > tl_max_oct:
            smoke_gate_failures.append(f"audio_octave_delta={oct_d:.2f}dB > {tl_max_oct:.1f}dB")
        if d_lufs > eff_max_lufs:
            strict_gate_failures.append(f"strict_audio_lufs_delta={d_lufs:.2f}dB > {eff_max_lufs:.1f}dB")
        if env_c < eff_min_env:
            strict_gate_failures.append(f"strict_audio_envelope_corr={env_c:.3f} < {eff_min_env:.2f}")
        if oct_d > eff_max_oct:
            strict_gate_failures.append(f"strict_audio_octave_delta={oct_d:.2f}dB > {eff_max_oct:.1f}dB")

    video_cmp = {
        "oracle_mp4": oracle_meta.get("video_path"),
        "shift_mp4": shift_meta.get("video_path"),
        "side_by_side_mp4": None,
    }
    if video_cmp["oracle_mp4"] and video_cmp["shift_mp4"]:
        stitched = stitch_side_by_side_video(
            Path(video_cmp["oracle_mp4"]), Path(video_cmp["shift_mp4"]),
            report_dir / "side_by_side.mp4", audio_wav=o_wav,
        )
        video_cmp["side_by_side_mp4"] = str(stitched) if stitched else None

    trace_diff: dict[str, Any] | None = None
    o_trace_p = Path(oracle_meta["trace_jsonl"]) if oracle_meta.get("trace_jsonl") else None
    s_tel_p = Path(shift_meta["telemetry_jsonl"]) if shift_meta.get("telemetry_jsonl") else None
    if (o_trace_p and o_trace_p.is_file()) or (s_tel_p and s_tel_p.is_file()):
        try:
            diff_trace_mod = _load_sibling_module("_cls_diff_trace", "diff-trace.py")
            trace_diff = diff_trace_mod.analyze_traces(
                o_trace_p if (o_trace_p and o_trace_p.is_file()) else None,
                s_tel_p if (s_tel_p and s_tel_p.is_file()) else None,
                timeline.get("checkpoints", []),
                oracle_t0_offset_s=float(
                    oracle_meta.get("t0_since_launch_s")
                    or (float(oracle_meta.get("window_boot_s", 0.0) or 0.0) + float(oracle_meta.get("first_frame_wait_s", 0.0) or 0.0))
                ),
            )
            (report_dir / "oracle_trace_summary.json").write_text(
                json.dumps(trace_diff, indent=2) + "\n", encoding="utf-8"
            )
        except Exception as exc:
            trace_diff = {"error": str(exc)}

    smoke_passed = len(hard_fails) == 0 and len(smoke_gate_failures) == 0
    strict_parity_passed = len(hard_fails) == 0 and len(strict_gate_failures) == 0
    verdict_label = (
        "1:1 PARITY PASS"
        if strict_parity_passed
        else ("SMOKE ONLY (PARITY FAIL — GAPS OPEN)" if smoke_passed else "SLICE FAIL (HARD/SMOKE GAPS)")
    )
    return {
        "schema_version": 2,
        "generated_utc": datetime.now(timezone.utc).isoformat(),
        "slice_id": timeline["slice_id"],
        "title": timeline.get("title", timeline["slice_id"]),
        "game": timeline["game"],
        "seed": timeline.get("seed", "fresh"),
        "passed": strict_parity_passed,
        "strict_parity_passed": strict_parity_passed,
        "smoke_passed": smoke_passed,
        "verdict": verdict_label,
        "hard_fails": hard_fails,
        "gate_failures": strict_gate_failures,
        "smoke_gate_failures": smoke_gate_failures,
        "strict_floors_applied": strict_floors,
        "visual_summary": {
            "checkpoints_total": len(checkpoint_results),
            "checkpoints_measured": len(ms_ssims),
            "mean_ms_ssim": mean_ms_ssim,
            "mean_ssim": mean_ssim,
            "mean_delta_e00": mean_de00,
        },
        "audio": audio_cmp,
        "video": video_cmp,
        "trace_diff": trace_diff,
        "checkpoints": checkpoint_results,
        "oracle_run": oracle_meta,
        "shift_run": shift_meta,
    }


def _rel_or_copy(src: str | None, dst_dir: Path, name: str) -> str | None:
    if not src:
        return None
    sp = Path(src)
    if not sp.is_file():
        return None
    dst = dst_dir / name
    if sp.resolve() != dst.resolve():
        shutil.copy2(sp, dst)
    return name


def render_side_by_side_html(summary: dict[str, Any], out_dir: Path) -> Path:
    out_dir.mkdir(parents=True, exist_ok=True)
    media_dir = out_dir / "media"
    media_dir.mkdir(parents=True, exist_ok=True)

    o_wav_rel = _rel_or_copy(summary["audio"].get("oracle_wav"), media_dir, "oracle_audio.wav")
    s_wav_rel = _rel_or_copy(summary["audio"].get("shift_wav"), media_dir, "shift_audio.wav")
    video_src = summary.get("video", {}).get("side_by_side_mp4")
    video_rel = _rel_or_copy(video_src or str(out_dir / "side_by_side.mp4"), media_dir, "side_by_side.mp4")
    video_html = (
        '<section class="card"><h2>Live Video: ORACLE (left) | SHIFT (right)</h2>'
        '<video controls preload="metadata" style="width:100%;max-width:1280px" '
        'src="media/side_by_side.mp4"></video></section>' if video_rel else ""
    )

    verdict_cls = "pass" if summary["passed"] else "fail"
    verdict_txt = str(summary.get("verdict") or ("1:1 PARITY PASS" if summary["passed"] else "SMOKE ONLY (PARITY FAIL)"))
    vs = summary["visual_summary"]
    apair = summary["audio"].get("pair") or {}
    o_as = summary["audio"].get("oracle_stats") or {}
    s_as = summary["audio"].get("shift_stats") or {}

    issues_html = ""
    all_issues = [("HARD FAIL", x) for x in summary["hard_fails"]] + [("GATE", x) for x in summary["gate_failures"]]
    if all_issues:
        items = "".join(
            f"<li><span class='tag {'hard' if kind == 'HARD FAIL' else 'gate'}'>{kind}</span> {html.escape(msg)}</li>"
            for kind, msg in all_issues
        )
        issues_html = f"<section class='card'><h2>Failure &amp; Mismatch Diagnostics</h2><ul class='issues'>{items}</ul></section>"

    cp_blocks: list[str] = []
    for cp in summary["checkpoints"]:
        cid = cp["id"]
        o_rel = _rel_or_copy(cp.get("oracle_png"), media_dir, f"oracle_{cid}.png")
        s_rel = _rel_or_copy(cp.get("shift_png"), media_dir, f"shift_{cid}.png")
        h_rel = _rel_or_copy(cp.get("heatmap_png"), media_dir, f"heatmap_{cid}.png")
        m = cp.get("metrics") or {}
        ms_s = f"{float(m['ms_ssim']):.4f}" if "ms_ssim" in m else "n/a"
        ssim_s = f"{float(m['ssim']):.4f}" if "ssim" in m else "n/a"
        de_s = f"{float(m['mean_delta_e00']):.2f}" if "mean_delta_e00" in m else "n/a"
        psnr_s = f"{float(m['psnr_db']):.2f} dB" if "psnr_db" in m else "n/a"
        img_tag = lambda rel, alt: (
            f"<img src='media/{html.escape(rel)}' alt='{html.escape(alt)}' loading='lazy'>"
            if rel
            else "<div class='missing'>MISSING FRAME</div>"
        )
        cp_blocks.append(
            f"<section class='card cp'>"
            f"<div class='cp-head'><h3>{html.escape(cid)} — {html.escape(str(cp.get('label', '')))} (t={cp['t_s']:.1f}s)</h3>"
            f"<div class='metrics'>MS-SSIM: <b>{ms_s}</b> | SSIM: <b>{ssim_s}</b> | &Delta;E00: <b>{de_s}</b> | "
            f"PSNR: <b>{psnr_s}</b> | Luma O/S: <b>{cp.get('oracle_luma')}</b> / <b>{cp.get('shift_luma')}</b></div></div>"
            f"<div class='grid3'>"
            f"<figure><figcaption>Oracle (lavender_shift.exe)</figcaption>{img_tag(o_rel, 'oracle')}</figure>"
            f"<figure><figcaption>Shift Engine (live carview.exe)</figcaption>{img_tag(s_rel, 'shift')}</figure>"
            f"<figure><figcaption>Pixel Diff Heatmap</figcaption>{img_tag(h_rel, 'heatmap')}</figure>"
            f"</div></section>"
        )

    audio_players = (
        f"<div class='grid2'>"
        f"<div><h4>Oracle Audio ({o_as.get('duration_s', 0)}s, RMS {o_as.get('rms_db', -120)} dB, LUFS {o_as.get('lufs', -70)})</h4>"
        + (f"<audio controls src='media/{o_wav_rel}'></audio>" if o_wav_rel else "<div class='missing'>NO ORACLE WAV</div>")
        + "</div>"
        f"<div><h4>Shift Audio ({s_as.get('duration_s', 0)}s, RMS {s_as.get('rms_db', -120)} dB, LUFS {s_as.get('lufs', -70)})</h4>"
        + (f"<audio controls src='media/{s_wav_rel}'></audio>" if s_wav_rel else "<div class='missing'>NO SHIFT WAV</div>")
        + "</div></div>"
    )
    audio_table = ""
    if apair:
        audio_table = (
            "<table class='kv'><tr>"
            f"<th>&Delta;LUFS</th><td>{apair.get('lufs_delta_db')} dB</td>"
            f"<th>Envelope Corr</th><td>{apair.get('envelope_corr')}</td>"
            f"<th>Max 10-Octave &Delta;</th><td>{apair.get('max_oct_band_delta_db')} dB</td>"
            f"<th>Centroid Err</th><td>{apair.get('centroid_rel_err_pct')}%</td>"
            f"<th>Audio Score</th><td>{apair.get('score_pct')}%</td>"
            "</tr></table>"
        )

    trace_html = ""
    td = summary.get("trace_diff")
    if isinstance(td, dict) and not td.get("error"):
        traj = td.get("trajectory") or {}
        xz = traj.get("pos_err_xz_m") or {}
        sp = traj.get("speed_err_kmh") or {}
        spawn = td.get("first_paired_spawn") or {}
        assets = td.get("oracle_assets_opened") or {}
        trace_html = (
            "<section class='card'><h2 style='margin-top:0'>White-Box Oracle Trace &amp; Trajectory Diff</h2>"
            "<table class='kv'><tr>"
            f"<th>Spawn &Delta;XZ</th><td>{spawn.get('spawn_err_xz_m', 'n/a')} m</td>"
            f"<th>Mean &Delta;XZ</th><td>{xz.get('mean', 'n/a')} m</td>"
            f"<th>Max &Delta;XZ</th><td>{xz.get('max', 'n/a')} m</td>"
            f"<th>Mean &Delta;Speed</th><td>{sp.get('mean', 'n/a')} km/h</td>"
            f"<th>Oracle ToD Hour</th><td>{spawn.get('oracle_tod_hour', 'n/a')}</td>"
            f"<th>World/UI/Audio Files Opened</th><td>"
            f"{(assets.get('world_pvs_props') or {}).get('count', 0)} / "
            f"{(assets.get('ui4_scenes') or {}).get('count', 0)} / "
            f"{(assets.get('audio_banks') or {}).get('count', 0)}</td>"
            "</tr></table></section>"
        )

    doc = f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<title>Live Session Parity — {html.escape(summary['slice_id'])}</title>
<style>
body{{font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:#0b1120;color:#e2e8f0;margin:0;padding:24px}}
.wrap{{max-width:1680px;margin:0 auto}}
header{{display:flex;justify-content:space-between;align-items:center;gap:16px;margin-bottom:20px}}
.badge{{padding:8px 14px;border-radius:8px;font-weight:700;font-size:14px}}
.badge.pass{{background:#14532d;color:#86efac;border:1px solid #22c55e}}
.badge.fail{{background:#450a0a;color:#fca5a5;border:1px solid #ef4444}}
.card{{background:#111827;border:1px solid #1f2937;border-radius:12px;padding:16px;margin-bottom:18px}}
.grid3{{display:grid;grid-template-columns:repeat(3,1fr);gap:12px}}
.grid2{{display:grid;grid-template-columns:repeat(2,1fr);gap:16px}}
figure{{margin:0;background:#030712;border:1px solid #1f2937;border-radius:8px;overflow:hidden}}
figcaption{{padding:6px 10px;font-size:12px;color:#94a3b8;border-bottom:1px solid #1f2937}}
figure img{{width:100%;display:block}}
.missing{{padding:48px 12px;text-align:center;color:#f87171;font-weight:700}}
.cp-head{{display:flex;justify-content:space-between;align-items:baseline;flex-wrap:wrap;gap:8px;margin-bottom:10px}}
.metrics{{font-size:13px;color:#cbd5e1}}
.kv{{width:100%;border-collapse:collapse;margin-top:12px;font-size:13px}}
.kv th,.kv td{{border:1px solid #1f2937;padding:6px 10px;text-align:left}}
.kv th{{background:#0f172a;color:#94a3b8}}
.issues{{margin:0;padding-left:18px}}
.issues li{{margin:4px 0}}
.tag{{display:inline-block;padding:2px 6px;border-radius:4px;font-size:11px;font-weight:700;margin-right:6px}}
.tag.hard{{background:#7f1d1d;color:#fecaca}}
.tag.gate{{background:#78350f;color:#fde68a}}
audio{{width:100%;margin-top:6px}}
</style></head><body><div class="wrap">
<header>
  <div><h1 style="margin:0">{html.escape(summary['title'])}</h1>
  <div style="color:#94a3b8;font-size:13px">game={html.escape(summary['game'])} | slice={html.escape(summary['slice_id'])} | seed={html.escape(str(summary['seed']))} | generated={html.escape(summary['generated_utc'])}</div></div>
  <div class="badge {verdict_cls}">{verdict_txt}</div>
</header>
<section class="card">
  <h2 style="margin-top:0">Summary Metrics</h2>
  <table class="kv"><tr>
    <th>Mean MS-SSIM</th><td>{vs['mean_ms_ssim']}</td>
    <th>Mean SSIM</th><td>{vs['mean_ssim']}</td>
    <th>Mean &Delta;E00</th><td>{vs['mean_delta_e00']}</td>
    <th>Checkpoints Measured</th><td>{vs['checkpoints_measured']} / {vs['checkpoints_total']}</td>
  </tr></table>
</section>
{issues_html}
{trace_html}
<section class="card"><h2 style="margin-top:0">Side-by-Side Live Audio</h2>{audio_players}{audio_table}</section>
{video_html}
{''.join(cp_blocks)}
</div></body></html>
"""
    report_html = out_dir / "report.html"
    report_html.write_text(doc, encoding="utf-8")
    return report_html


def record_slice_result(game: str, summary: dict[str, Any]) -> Path:
    """Update `parity/<game>/live_slices.json` with this slice's verified Oracle-vs-Shift result."""
    out_path = ROOT / "parity" / game / "live_slices.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    doc: dict[str, Any] = {"schema_version": 1, "game": game, "slices": {}}
    if out_path.is_file():
        try:
            loaded = json.loads(out_path.read_text(encoding="utf-8"))
            if isinstance(loaded, dict) and isinstance(loaded.get("slices"), dict):
                doc = loaded
        except Exception:
            pass

    apair = summary["audio"].get("pair") or {}
    doc["updated_utc"] = summary["generated_utc"]
    doc["slices"][summary["slice_id"]] = {
        "title": summary["title"],
        "passed": bool(summary["strict_parity_passed"]),
        "strict_parity_passed": bool(summary["strict_parity_passed"]),
        "smoke_passed": bool(summary["smoke_passed"]),
        "verdict": summary.get("verdict"),
        "hard_fails": list(summary["hard_fails"]),
        "gate_failures": list(summary["gate_failures"]),
        "smoke_gate_failures": list(summary.get("smoke_gate_failures", [])),
        "mean_ms_ssim": summary["visual_summary"]["mean_ms_ssim"],
        "mean_ssim": summary["visual_summary"]["mean_ssim"],
        "mean_delta_e00": summary["visual_summary"]["mean_delta_e00"],
        "audio_score_pct": apair.get("score_pct"),
        "audio_lufs_delta_db": apair.get("lufs_delta_db"),
        "audio_envelope_corr": apair.get("envelope_corr"),
        "audio_max_oct_band_delta_db": apair.get("max_oct_band_delta_db"),
        "generated_utc": summary["generated_utc"],
    }
    slices = doc["slices"]
    n_total = len(slices)
    n_strict = sum(1 for s in slices.values() if bool(s.get("strict_parity_passed", False)))
    n_smoke = sum(1 for s in slices.values() if bool(s.get("smoke_passed", s.get("passed", False))))
    doc["slices_total"] = n_total
    doc["slices_passed"] = n_strict
    doc["slices_smoke_passed"] = n_smoke
    doc["pass_rate_pct"] = round(100.0 * n_strict / max(1, n_total), 2)
    doc["smoke_pass_rate_pct"] = round(100.0 * n_smoke / max(1, n_total), 2)
    out_path.write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
    return out_path


def clocked_wav_start(wav: Path, zero_ns: int, stats: dict[str, Any]) -> float | None:
    """Place the PCM frame containing timeline zero using the SDL callback clock."""
    path = wav.with_suffix(wav.suffix + ".clock.csv")
    rate = stats["sample_rate"]
    points: list[tuple[int, int]] = []
    try:
        with path.open(encoding="ascii") as clock:
            if clock.readline().strip() != "frame,qpc_ns":
                return None
            for line in clock:
                frame, stamp_ns = map(int, line.strip().split(","))
                if frame < 0 or frame >= stats["frames"] or stamp_ns <= 0:
                    return None
                if points and (frame <= points[-1][0] or stamp_ns <= points[-1][1]):
                    return None
                points.append((frame, stamp_ns))
    except (OSError, ValueError):
        return None
    if not points or points[0][0] != 0:
        return None

    if zero_ns <= points[0][1]:
        return (points[0][1] - zero_ns) / 1e9
    before, after = points[-1], None
    for left, right in zip(points, points[1:]):
        if zero_ns <= right[1]:
            before, after = left, right
            break
    elapsed_s = (zero_ns - before[1]) / 1e9
    frames_at_zero = before[0] + elapsed_s * rate
    if after:
        callback_duration = (after[1] - before[1]) / 1e9
        frames_at_zero = before[0] + (after[0] - before[0]) * elapsed_s / callback_duration
    if frames_at_zero >= stats["frames"]:
        return None
    return -frames_at_zero / rate


def sdl_audio_windows(oracle_wav: Path, tap_wav: Path, oracle: dict[str, Any], shift: dict[str, Any],
                      oracle_stats: dict[str, Any], tap_stats: dict[str, Any], diff_audio: Any) -> Any:
    tap_zero = shift.get("timeline_zero_qpc_ns")
    oracle_zero = oracle.get("timeline_zero_qpc_ns")
    if tap_zero is not None:
        tap_start = clocked_wav_start(tap_wav, tap_zero, tap_stats)
        if tap_start is None:
            return None
        oracle_start = clocked_wav_start(oracle_wav, oracle_zero, oracle_stats) if oracle_zero is not None else None
        source = "sdl_callback_qpc" if oracle_start is None else "both_qpc"
        oracle_start = oracle_start if oracle_start is not None else 0.0
    elif "audio_tap_end_s" in shift:
        # Compatibility for archived runs recorded before callback timestamps existed.
        tap_start = shift["audio_tap_end_s"] - tap_stats["duration_s"]
        oracle_start, source = 0.0, "legacy_close_estimate"
    else:
        return None
    windows = diff_audio.audio_overlap_windows(oracle_start, oracle_stats["duration_s"],
                                               tap_start, tap_stats["duration_s"])
    return (windows, tap_start, source) if windows else None


def record_live_audio(out_path: Path, game: str, slice_id: str, oracle: dict[str, Any],
                      shift: dict[str, Any], diff_audio: Any) -> bool:
    if oracle.get("crashed") or shift.get("crashed") or shift.get("exit_code") != 0:
        return False
    if not oracle.get("wav_path") or not shift.get("audio_tap_wav"):
        return False
    oracle_wav, tap_wav = Path(oracle["wav_path"]), Path(shift["audio_tap_wav"])
    oracle_stats = measure_wav_stats(oracle_wav, diff_audio)
    tap_stats = measure_wav_stats(tap_wav, diff_audio)
    if oracle_stats["silent"] or tap_stats["silent"]:
        return False

    alignment = sdl_audio_windows(oracle_wav, tap_wav, oracle, shift, oracle_stats, tap_stats, diff_audio)
    if alignment is None:
        return False
    windows, tap_start_s, source = alignment
    probe = diff_audio.compare_audio_pair(oracle_wav, tap_wav, probe_name=slice_id,
                                         oracle_window_s=windows[0], shift_window_s=windows[1])
    probe["tap_start_relative_to_timeline_s"] = round(tap_start_s, 6)
    probe["tap_clock_source"] = source
    probe["tap_total_duration_s"] = tap_stats["duration_s"]
    probes = {}
    if out_path.is_file():
        prior = json.loads(out_path.read_text(encoding="utf-8"))
        if prior.get("game") == game and prior.get("capture_source") == "live_sdl_tap":
            probes = {p["probe"]: p for p in prior["probes"]}
    probes[slice_id] = probe
    diff_audio.write_audio_report(out_path, game, [probes[key] for key in sorted(probes)], "live_sdl_tap")
    return True


def prepare_oracle_user_dir(seed: str, dst_dir: Path, seeds_root: Path) -> None:
    dst_dir.mkdir(parents=True, exist_ok=True)
    # Reset only profile/save directories so lavender_shift's Vulkan shader cache stays warm across runs.
    for sub in ("B13EBABEBABEBABE", "0000000000000000"):
        target = dst_dir / sub
        if target.exists():
            shutil.rmtree(target, ignore_errors=True)
    if seed != "fresh":
        src = seeds_root / seed
        if not src.is_dir():
            raise FileNotFoundError(f"Oracle seed directory not found: {src}")
        for sub in ("B13EBABEBABEBABE", "0000000000000000"):
            if (src / sub).exists():
                shutil.copytree(src / sub, dst_dir / sub)
    (dst_dir / "config").mkdir(parents=True, exist_ok=True)
    (dst_dir / "config" / "lavender_shift.toml").write_text(CLEAN_ORACLE_TOML, encoding="utf-8")


def prepare_shift_state_dir(seed: str, dst_dir: Path, seeds_root: Path) -> Path:
    if dst_dir.exists():
        shutil.rmtree(dst_dir, ignore_errors=True)
    dst_dir.mkdir(parents=True, exist_ok=True)
    if seed != "fresh":
        src = seeds_root / seed / "shift_state"
        if src.is_dir():
            for child in src.iterdir():
                target = dst_dir / child.name
                if child.is_dir():
                    shutil.copytree(child, target)
                else:
                    shutil.copy2(child, target)
    return dst_dir


def run_self_test() -> int:
    import numpy as np
    from PIL import Image

    diff_visual = _load_sibling_module("_cls_diff_visual", "diff-visual.py")
    diff_audio = _load_sibling_module("_cls_diff_audio", "diff-audio.py")

    with tempfile.TemporaryDirectory(prefix="shift_live_session_test_") as td:
        tmp = Path(td)
        # 1. Timeline schema validation: valid passes, forbidden jump_stage/trigger_event fail.
        valid_tl = {
            "schema_version": 1,
            "slice_id": "selftest_slice",
            "title": "Self-Test Slice",
            "game": "fh2",
            "seed": "fresh",
            "resolution": [160, 90],
            "duration_s": 4.0,
            "gates": {
                "min_mean_ms_ssim": 0.90,
                "max_mean_delta_e00": 5.0,
                "max_lufs_delta_db": 3.0,
                "min_audio_envelope_corr": 0.80,
                "max_audio_octave_delta_db": 6.0,
            },
            "events": [
                {"t_s": 0.5, "action": "tap", "buttons": ["A"], "hold_s": 0.1},
                {"t_s": 1.5, "action": "set", "buttons": ["START"], "rt": 200, "lx": 12000},
            ],
            "checkpoints": [{"id": "cp01", "t_s": 1.0, "label": "CP 1", "expect_non_black": True}],
        }
        tl_path = tmp / "valid.xpad.json"
        tl_path.write_text(json.dumps(valid_tl), encoding="utf-8")
        loaded = load_and_validate_timeline(tl_path)
        sched = expand_xpad_schedule(loaded["events"])
        assert len(sched) == 3, f"expected 3 schedule transitions, got {len(sched)}"
        assert sched[0][1]["buttons"] == 0x1000 and sched[1][1]["buttons"] == 0

        for bad_verb in ("jump_stage", "trigger_event"):
            bad_tl = dict(valid_tl)
            bad_tl["events"] = [{"t_s": 0.5, "action": bad_verb, "buttons": []}]
            bp = tmp / f"bad_{bad_verb}.xpad.json"
            bp.write_text(json.dumps(bad_tl), encoding="utf-8")
            failed = False
            try:
                load_and_validate_timeline(bp)
            except ValueError:
                failed = True
            assert failed, f"Forbidden verb {bad_verb} must be rejected"

        # 2. Matched images + matched WAV -> PASS + heatmap + HTML report generated.
        grad = np.zeros((90, 160, 3), dtype=np.uint8)
        grad[:, :, 0] = np.linspace(40, 220, 160, dtype=np.uint8)[None, :]
        grad[:, :, 1] = np.linspace(30, 180, 90, dtype=np.uint8)[:, None]
        grad[:, :, 2] = 96
        o_png, s_png = tmp / "o.png", tmp / "s.png"
        Image.fromarray(grad).save(o_png)
        Image.fromarray(grad).save(s_png)

        sr = 48000
        t = np.arange(sr, dtype=np.float32) / float(sr)
        sig = 0.25 * np.sin(2.0 * np.pi * 440.0 * t)
        stereo = np.stack([sig, sig], axis=1)
        o_wav, s_wav = tmp / "o.wav", tmp / "s.wav"
        diff_audio.write_wav_multichannel(o_wav, sr, stereo, bit_depth=16)
        diff_audio.write_wav_multichannel(s_wav, sr, stereo, bit_depth=16)

        o_meta = {"crashed": False, "wav_path": str(o_wav), "checkpoints": {"cp01": {"ok": True, "path": str(o_png), "mean_luma": 120.0}}}
        s_meta = {"crashed": False, "wav_path": str(s_wav), "checkpoints": {"cp01": {"ok": True, "path": str(s_png), "mean_luma": 120.0}}}
        if shutil.which("ffmpeg"):
            for meta, name in ((o_meta, "oracle"), (s_meta, "shift")):
                mp4 = tmp / f"{name}.mp4"
                recorder = LiveVideoRecorder(mp4, fps=10, size=(160, 90))
                try:
                    for i in range(10):
                        recorder.write(Image.fromarray(np.roll(grad, i, axis=1)))
                finally:
                    recorder.close()
                assert recorder.error is None, recorder.error
                assert recorder.frames == 10, recorder.frames
                assert mp4.is_file() and mp4.stat().st_size > 0
                meta["video_path"] = str(mp4)
            stitched = stitch_side_by_side_video(tmp / "oracle.mp4", tmp / "shift.mp4", tmp / "side_by_side.mp4", o_wav)
            assert stitched is not None and stitched.stat().st_size > 0
        else:
            print("compare-live-session self-test: ffmpeg not on PATH; MP4 checks skipped.")
        rep_dir = tmp / "rep_pass"
        summary_ok = evaluate_session_comparison(loaded, o_meta, s_meta, rep_dir, diff_visual, diff_audio)
        assert summary_ok["passed"], f"Expected identical pair to pass, got {summary_ok['hard_fails']} {summary_ok['gate_failures']}"
        html_p = render_side_by_side_html(summary_ok, rep_dir)
        assert html_p.is_file() and (rep_dir / "heatmap_cp01.png").is_file()
        if shutil.which("ffmpeg"):
            assert Path(summary_ok["video"]["side_by_side_mp4"]).stat().st_size > 0
            assert (rep_dir / "media" / "side_by_side.mp4").stat().st_size > 0
            assert '<video controls preload="metadata"' in html_p.read_text(encoding="utf-8")

        # 3. Silent Shift WAV + black Shift frame -> MUST HARD FAIL.
        s_black = tmp / "s_black.png"
        Image.fromarray(np.zeros((90, 160, 3), dtype=np.uint8)).save(s_black)
        s_silent = tmp / "s_silent.wav"
        diff_audio.write_wav_multichannel(s_silent, sr, np.zeros_like(stereo), bit_depth=16)
        s_bad_meta = {"crashed": False, "wav_path": str(s_silent), "checkpoints": {"cp01": {"ok": True, "path": str(s_black), "mean_luma": 0.0}}}
        summary_bad = evaluate_session_comparison(loaded, o_meta, s_bad_meta, tmp / "rep_fail", diff_visual, diff_audio)
        assert not summary_bad["passed"], "Silent audio + black frame must fail"
        assert any("shift_frame_black" in e for e in summary_bad["hard_fails"]), summary_bad["hard_fails"]
        assert any("shift_audio_silent" in e for e in summary_bad["hard_fails"]), summary_bad["hard_fails"]

        audio_report = tmp / "audio_parity.json"
        audio_meta = {"exit_code": 0, "wav_path": str(s_wav), "audio_tap_end_s": 1.0}
        assert not record_live_audio(audio_report, "fh2", "probe", o_meta, audio_meta, diff_audio)
        audio_meta["audio_tap_wav"] = str(s_silent)
        assert not record_live_audio(audio_report, "fh2", "probe", o_meta, audio_meta, diff_audio)
        assert not audio_report.exists()
        s_tap = tmp / "s_tap.wav"
        diff_audio.write_wav_multichannel(
            s_tap, sr, np.concatenate((np.zeros_like(stereo), stereo, np.zeros_like(stereo))), bit_depth=16
        )
        audio_meta.update(wav_path=str(s_silent), audio_tap_wav=str(s_tap), audio_tap_end_s=2.0)
        assert record_live_audio(audio_report, "fh2", "probe", o_meta, audio_meta, diff_audio)
        assert record_live_audio(audio_report, "fh2", "second_probe", o_meta, audio_meta, diff_audio)
        assert record_live_audio(audio_report, "fh2", "probe", o_meta, audio_meta, diff_audio)
        report = json.loads(audio_report.read_text(encoding="utf-8"))
        assert report["capture_source"] == "live_sdl_tap" and report["probes_compared"] == 2 and report["passed"]

        clock = s_tap.with_suffix(".wav.clock.csv")
        epoch = 10_000_000_000
        audio_meta["timeline_zero_qpc_ns"] = epoch + 1_000_000_000
        tap_stats = measure_wav_stats(s_tap, diff_audio)
        clock.write_text(f"frame,qpc_ns\n0,{epoch}\n{sr},{epoch + 1_000_000_000}\n", encoding="ascii")
        assert clocked_wav_start(s_tap, audio_meta["timeline_zero_qpc_ns"], tap_stats) == -1.0
        assert clocked_wav_start(s_tap, epoch - 250_000_000, tap_stats) == 0.25
        assert record_live_audio(audio_report, "fh2", "probe", o_meta, audio_meta, diff_audio)
        clock.unlink()
        assert not record_live_audio(audio_report, "fh2", "probe", o_meta, audio_meta, diff_audio)

        # 4. Relaxed timeline gate MUST NOT bypass strict 1:1 parity floors (Q018 anti-hallucination).
        relaxed_tl = dict(loaded)
        relaxed_tl["gates"] = {
            "min_mean_ms_ssim": 0.30,
            "max_mean_delta_e00": 40.0,
            "max_lufs_delta_db": 20.0,
            "min_audio_envelope_corr": 0.0,
            "max_audio_octave_delta_db": 40.0,
        }
        shifted = np.roll(grad, 40, axis=1).copy()
        shifted[:, :, 0] = np.clip(shifted[:, :, 0].astype(np.int32) // 2 + 20, 0, 255).astype(np.uint8)
        inv_png = tmp / "inv.png"
        Image.fromarray(shifted).save(inv_png)
        s_inv_meta = {"crashed": False, "wav_path": str(s_wav), "checkpoints": {"cp01": {"ok": True, "path": str(inv_png), "mean_luma": 100.0}}}
        summary_relaxed = evaluate_session_comparison(relaxed_tl, o_meta, s_inv_meta, tmp / "rep_relaxed", diff_visual, diff_audio)
        assert summary_relaxed["smoke_passed"], f"Expected relaxed smoke pass, got {summary_relaxed['smoke_gate_failures']}"
        assert not summary_relaxed["strict_parity_passed"], "Relaxed timeline gate must NEVER pass strict 1:1 parity floor"
        assert not summary_relaxed["passed"], "summary['passed'] must equal strict_parity_passed"
        assert "SMOKE ONLY" in summary_relaxed["verdict"], summary_relaxed["verdict"]

        # 5. Isolated Shift state-dir seeding.
        seeds_root = tmp / "seeds"
        seed_save = seeds_root / "freeroam" / "shift_state" / "games" / "fh2" / "saves" / "default"
        seed_save.mkdir(parents=True, exist_ok=True)
        (seed_save / "fh2_save.txt").write_text("car AUD_R8Plus_13\n", encoding="utf-8")
        dst_state = prepare_shift_state_dir("freeroam", tmp / "_shift_state", seeds_root)
        assert (dst_state / "games" / "fh2" / "saves" / "default" / "fh2_save.txt").is_file()

    print("compare-live-session self-test: all checks passed.")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Live Oracle vs Shift side-by-side parity harness.")
    parser.add_argument("--timeline", type=Path, help="Path to .xpad.json input timeline.")
    parser.add_argument("--out-dir", type=Path, help="Output directory for report.html and session_parity.json.")
    parser.add_argument("--carview", type=Path, default=ROOT / "build" / "apps" / "carview" / "carview.exe")
    parser.add_argument("--oracle-bin-dir", type=Path, default=ROOT / ".local" / "truth" / "fh2" / "oracle-bin")
    parser.add_argument("--disc-dir", type=Path, default=ROOT / ".local" / "truth" / "fh2" / "assets" / "disc")
    parser.add_argument("--update-dir", type=Path, default=ROOT / ".local" / "truth" / "fh2" / "assets" / "update")
    parser.add_argument("--seeds-dir", type=Path, default=ROOT / ".local" / "truth" / "fh2" / "oracles" / "seeds")
    parser.add_argument("--seed", type=str, default=None, help="Optional seed override (defaults to timeline seed).")
    parser.add_argument("--record-slice", action="store_true", help="Record live slice and SDL audio measurements.")
    parser.add_argument("--self-test", action="store_true", help="Run deterministic unit self-test.")
    parser.add_argument("--no-video", action="store_true", help="Disable continuous MP4 video recording.")
    parser.add_argument("--video-fps", type=int, default=15, help="Video frame rate (default: 15).")
    args = parser.parse_args(argv)
    if args.video_fps <= 0:
        parser.error("--video-fps must be positive")

    if args.self_test:
        return run_self_test()

    if not args.timeline or not args.timeline.is_file():
        print("ERROR: --timeline <file.xpad.json> is required.", file=sys.stderr)
        return 2

    timeline = load_and_validate_timeline(args.timeline)
    game = str(timeline["game"])
    slice_id = str(timeline["slice_id"])
    seed = str(args.seed if args.seed else timeline.get("seed", "fresh"))
    res = timeline.get("resolution", [1280, 720])
    out_dir = (args.out_dir or (ROOT / ".local" / "truth" / game / "reports" / "live_sessions" / slice_id)).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    diff_visual = _load_sibling_module("_cls_diff_visual", "diff-visual.py")
    diff_audio = _load_sibling_module("_cls_diff_audio", "diff-audio.py")

    oracle_exe = args.oracle_bin_dir / "lavender_shift.exe"
    wasapi_exe = args.oracle_bin_dir / "wasapi_pid_capture.exe"
    if not oracle_exe.is_file():
        print(f"ERROR: Oracle binary missing: {oracle_exe}", file=sys.stderr)
        return 2
    if not args.carview.is_file():
        print(f"ERROR: carview binary missing: {args.carview}", file=sys.stderr)
        return 2

    oracle_work = out_dir / "oracle"
    shift_work = out_dir / "shift"
    oracle_user = out_dir / "_oracle_user"
    prepare_oracle_user_dir(seed, oracle_user, args.seeds_dir)

    pad = OraclePadBridge("Local\\FH2OraclePad")
    try:
        # 1. Run Oracle (lavender_shift.exe) with white-box runtime tracer enabled.
        oracle_work.mkdir(parents=True, exist_ok=True)
        oracle_trace_jsonl = oracle_work / "oracle_trace.jsonl"
        oracle_cmd = [
            str(oracle_exe),
            f"--game_data_root={args.disc_dir}",
            f"--update_data_root={args.update_dir}",
            f"--user_data_root={oracle_user}",
            f"--lavender_oracle_trace={oracle_trace_jsonl}",
            "--xex_apply_patches=true",
            "--gpu_backend=vulkan",
            "--xam_xstudio_request_unsupported=true",
            "--gpu_read_pointer_publish_dwords=1024",
            "--input_backend=xinput",
        ]
        print(f"=== Running Oracle ({slice_id}, seed={seed}) ===", flush=True)
        oracle_meta = drive_live_process(
            "oracle",
            oracle_cmd,
            cwd=args.oracle_bin_dir,
            env=dict(os.environ),
            timeline=timeline,
            out_dir=oracle_work,
            wasapi_exe=wasapi_exe if wasapi_exe.is_file() else None,
            pad=pad,
            record_video=not args.no_video,
            video_fps=args.video_fps,
        )
        oracle_meta["trace_jsonl"] = str(oracle_trace_jsonl)

        # 2. Run Live Windowed Shift Engine (carview.exe) with identical Local\FH2OraclePad timeline.
        shift_tap_wav = shift_work / "shift_sdl_tap.wav"
        shift_tap_wav.unlink(missing_ok=True)
        shift_tap_wav.with_suffix(".wav.clock.csv").unlink(missing_ok=True)
        shift_tel_jsonl = shift_work / "shift_telemetry.jsonl"
        skip_intro = bool(timeline.get("skip_intro_movies", True))
        shift_cmd = [
            str(args.carview),
            "--game",
            game,
            "--game-dir",
            str(args.disc_dir),
            "--size",
            f"{int(res[0])}x{int(res[1])}",
            "--no-fullscreen",
            "--no-settings",
            "--skip-intro-movies" if skip_intro else "--no-skip-intro-movies",
            "--audio-tap",
            str(shift_tap_wav),
            "--physics-jsonl",
            str(shift_tel_jsonl),
        ]
        if args.update_dir.is_dir():
            shift_cmd.extend(["--tu", str(args.update_dir)])
        shift_env = dict(os.environ)
        shift_env["SHIFT_ORACLE_PAD"] = "Local\\FH2OraclePad"
        if seed == "fresh":
            shift_cmd.append("--no-save")
        else:
            shift_state = prepare_shift_state_dir(seed, out_dir / "_shift_state", args.seeds_dir)
            shift_cmd.extend(["--state-root", str(shift_state)])
            shift_env["SHIFT_STATE_ROOT"] = str(shift_state)
        print(f"=== Running Live Shift ({slice_id}, seed={seed}) ===", flush=True)
        shift_meta = drive_live_process(
            "shift",
            shift_cmd,
            cwd=ROOT,
            env=shift_env,
            timeline=timeline,
            out_dir=shift_work,
            wasapi_exe=wasapi_exe if wasapi_exe.is_file() else None,
            pad=pad,
            record_video=not args.no_video,
            video_fps=args.video_fps,
        )
        shift_meta["audio_tap_wav"] = str(shift_tap_wav)
        shift_meta["telemetry_jsonl"] = str(shift_tel_jsonl)
    finally:
        pad.close()

    summary = evaluate_session_comparison(timeline, oracle_meta, shift_meta, out_dir, diff_visual, diff_audio)
    json_path = out_dir / "session_parity.json"
    json_path.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    html_path = render_side_by_side_html(summary, out_dir)

    if args.record_slice:
        rec_path = record_slice_result(game, summary)
        print(f"[parity] recorded slice summary -> {rec_path}", flush=True)
        audio_path = ROOT / "parity" / game / "audio_parity.json"
        if record_live_audio(audio_path, game, slice_id, oracle_meta, shift_meta, diff_audio):
            print(f"[parity] recorded SDL audio tap comparison -> {audio_path}", flush=True)
        else:
            print("[parity] No completed non-silent Oracle and SDL audio tap pair to record.", flush=True)

    print(
        f"[parity] slice={slice_id} verdict=\"{summary['verdict']}\" "
        f"strict_parity={summary['strict_parity_passed']} smoke={summary['smoke_passed']} "
        f"ms_ssim={summary['visual_summary']['mean_ms_ssim']:.4f} "
        f"de00={summary['visual_summary']['mean_delta_e00']:.2f} "
        f"hard_fails={len(summary['hard_fails'])} strict_gate_fails={len(summary['gate_failures'])}",
        flush=True,
    )
    print(f"[parity] report -> {html_path}", flush=True)
    return 0 if summary["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
