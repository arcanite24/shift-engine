"""Validate the two independent career observers and the private controller journal."""
from pathlib import Path

import live_evidence as live
import oracle_session
from vehicle_evidence import require


def validate_journal(folder, manifest, trace, rows):
    root = folder.resolve()
    meta = manifest["runs"]["oracle"]
    journal = root / "controller.jsonl"
    require(manifest["diagnostic_only"] is True and manifest["original_unchanged"] is True,
            "Not an isolated diagnostic run")
    require(manifest["trace_sha256"] == live.file_digest(trace)
            and manifest["controller_log_sha256"] == live.file_digest(journal),
            "Changed telemetry or controller record")
    require(live.digest(oracle_session.profile_files(root / "oracle/user")) == manifest["saved_sha256"],
            "Changed post-exit profile")
    require(manifest["manifest"]["controller_sha256"] == live.file_digest(Path(oracle_session.__file__)),
            "Controller source changed")
    require(meta["first_frame_qpc_ns"] <= meta["timeline_zero_qpc_ns"], "Invalid frame time")
    previous = meta["timeline_zero_qpc_ns"]
    writes = 0
    requests = []
    for raw in journal.read_bytes().splitlines(keepends=True):
        require(raw.endswith(b"\n"), "Truncated controller log")
        record = live.parse_json(raw)
        if "request" in record:
            require(record["driver_sha256"] == live.file_digest(Path(__file__).with_name("oracle_drive.py")),
                    "Driver source changed")
            requests.append(record)
            continue
        if "mounted_inputs" in record:
            require(requests and "inputs" not in requests[-1], "Unexpected mounted receipt")
            requests[-1]["inputs"] = {k: dict(sha256=v["sha256"], layer=v["winner"]["layer"])
                                      for k, v in record["mounted_inputs"].items()}
            continue
        state = record["state"]
        require(type(record["qpc_ns"]) is int and record["qpc_ns"] >= previous, "Unordered controller clock")
        for axis, value in state.items():
            limits = {"rt": (0, 255), "lt": (0, 255), "buttons": (0, 65535),
                      **{k: (-32768, 32767) for k in ("lx", "ly", "rx", "ry")}}
            require(axis in limits and type(value) is int and limits[axis][0] <= value <= limits[axis][1],
                    "Invalid controller state")
        previous = record["qpc_ns"]
        writes += 1
    require(writes and not state and rows[0]["qpc_ns"] < previous <= rows[-1]["qpc_ns"] + live.FRAME_NS,
            "No complete controller interval")
    return dict(writes=writes, requests=requests, seed_sha256=manifest["manifest"]["seed_sha256"],
                saved_sha256=manifest["saved_sha256"], journal_sha256=manifest["controller_log_sha256"])


def verify_chain(captures, stages, inputs, original=None):
    """Require an uninterrupted sequence of private saves and controller-earned results."""
    previous = live.digest(oracle_session.profile_files(original)) if original else None
    for capture in captures:
        controller = capture.get("controller")
        require(controller and not capture.get("rejected"), "Expected an isolated controller capture")
        if previous is not None:
            require(controller["seed_sha256"] == previous, "Discontinuous original profile")
        previous = controller["saved_sha256"]
        observations = [(stage, obs) for stage in stages for obs in stage["grid_observations"]
                        if obs["trace_sha256"] == capture["sha256"]]
        require(len(observations) == 1, "Expected one grid per capture")
        stage, obs = observations[0]
        require((obs["career"] or {}).get("corroborated_place"), "Missing result in profile chain")
        route = f"media/aiopenworld.zip!anthem/ribbon_00/route{stage['route']}.owt"
        keys = ("media/db/gamedb.slt", route)
        matches = [r for r in controller["requests"]
                   if r["request"].split()[:3] == ["drive", "race", str(stage["event"])] and "inputs" in r]
        require(matches and all(r["inputs"].get(k) == dict(sha256=inputs[k]["sha256"],
                    layer=inputs[k]["winner"]["layer"]) for r in matches for k in keys),
                "Race controller inputs differ from mounted event")
    require(stages and len(captures) == len(stages) and all(len(s["grid_observations"]) == 1 for s in stages),
            "Expected a unique result for each event")


def credits(transitions):
    """Split observed balances at the first place signal. No award attribution by time alone."""
    split = next((i for i, t in enumerate(transitions) if t["sample"]["career"]["place"]
                  or t["sample"]["rewards"]["place"]), None)
    amounts = [t["sample"]["credits"] for t in transitions]
    if not all(type(x) is int and x >= 0 for x in amounts):
        return None
    prior = amounts[split - 1] if split else None
    changes = [dict(step=transitions[i]["step"], delta=amounts[i] - amounts[i-1])
               for i in range(1, len(amounts)) if amounts[i] != amounts[i-1]]
    return dict(at_grid=amounts[0], last_before_place=prior, last_with_components=amounts[-1],
                first_place_step=transitions[split]["step"] if split is not None else None, changes=changes,
                before_place_delta=None if prior is None else prior - amounts[0],
                from_place_delta=None if prior is None else amounts[-1] - prior)


def owner(row, event, race):
    component, rewards = row["career"], row["race_rewards"]
    return all(c.get("status") == "sampled" and (c["event_id"], c["race_id"]) == (event, race)
               for c in (component, rewards))


def progress(window, rows, event, race):
    """Require two independent IDs at grid and retain transitions through result processing."""
    first = window[0]
    require(owner(first, event, race), "Grid and running career components disagree")
    bucket = first["career"]["car_bucket"]
    transitions, cursors = [], []
    places = set()
    for row in rows[first["sample_seq"]:]:
        if not owner(row, event, race):
            require(row["step"] > window[-1]["step"], "Career identity changed during race")
            break
        career, rewards = row["career"], row["race_rewards"]
        require(career["car_bucket"] == bucket, "Selected bucket changed during race")
        for place in (career["place"], rewards["place"]):
            require(type(place) is int and 0 <= place <= first["car_count"], "Impossible place")
            if place:
                places.add(place)
        sample = dict(career=career, rewards=rewards, credits=row["credits"])
        if not transitions or sample != transitions[-1]["sample"]:
            transitions.append(dict(step=row["step"], qpc_ns=row["qpc_ns"], sample=sample))
        for c in row["vehicles"] or []:
            if not c or not c["is_player"]:
                continue
            gate = c["probes"]["checkpoints"]
            if gate and (not cursors or cursors[-1]["tracker"] != gate):
                cursors.append(dict(step=row["step"], tracker=gate))
    require(len(places) <= 1, "Conflicting result observations")
    place = next(iter(places), None)
    matched = bool(place and any(t["sample"]["career"]["place"] == t["sample"]["rewards"]["place"] == place
                                for t in transitions))
    return dict(event_id=event, race_id=race, selected_bucket=bucket, place_observed=place,
                corroborated_place=matched, transitions=transitions, checkpoint_cursor=cursors,
                credits=credits(transitions))
