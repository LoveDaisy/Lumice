#!/usr/bin/env python3
"""Summarize opt-in gui_test desktop-composition traces; no timing thresholds.

Latencies end at desktop capture completion, an observation upper bound. Report every
committed epoch, including epochs never observed; do not silently compute a distribution
from the surviving frames and call it coverage. The raw JSONL retains RGB signatures.
"""

import argparse
import json
import math
from pathlib import Path


def distribution(values):
    if not values:
        return {"n": 0, "p50": None, "p95": None, "max": None}
    ordered = sorted(values)
    return {
        "n": len(values),
        "p50": ordered[math.ceil(0.5 * len(ordered)) - 1],
        "p95": ordered[math.ceil(0.95 * len(ordered)) - 1],
        "max": ordered[-1],
    }


def distance(a, b):
    if len(a) != 32 * 24 * 3 or len(b) != len(a):
        raise ValueError("invalid RGB signature dimensions")
    return math.dist(a, b) / math.sqrt(len(a))


def has_signal(signature):
    """Match PreviewHasSignal: spatial variation in at least one RGB channel."""
    if len(signature) != 32 * 24 * 3 or any(not math.isfinite(x) for x in signature):
        raise ValueError("invalid RGB signature")
    return any(max(signature[c::3]) - min(signature[c::3]) > 8 for c in range(3))


def associate_desktop(rows, possible_sources_by_frame=None):
    """Replay only draws available at capture time, independently of recorded verdicts."""
    history = []
    matches = {}
    swapped = {}
    commits = {r["epoch"]: r["ms"] for r in rows if r["event"] in {"commit_end", "initial_commit_end"}}
    for row in rows:
        if row["event"] == "draw":
            if row["epoch"] in commits and row["ms"] < commits[row["epoch"]]:
                raise ValueError("missing causal commit/draw boundary")
            signal = has_signal(row["reference"])
            valid = (has_signal(row["drawn"]) and has_signal(row["submitted"])
                     and distance(row["reference"], row["drawn"]) <= 4
                     and distance(row["reference"], row["submitted"]) <= 4)
            history.append((row, signal and valid))
        elif row["event"] == "desktop":
            current = next((d for d, _ in history if d["frame"] == row["frame"]), None)
            if current is None or not current["ms"] <= row["swap_return_ms"] <= row["capture_begin_ms"] <= row["ms"]:
                raise ValueError("missing causal draw/swap boundary")
            swapped[row["frame"]] = row["swap_return_ms"]
            if not has_signal(row["signature"]):
                continue
            available = [(d, valid) for d, valid in history if not d["overridden"]
                         and d["frame"] in swapped and swapped[d["frame"]] <= row["capture_begin_ms"]]
            # BOTH witnesses must agree for a candidate. EITHER can obscure identity,
            # even for an invalid draw or a reference outside the desktop tolerance.
            close = [(d, valid, distance(d["reference"], row["signature"]),
                      distance(d["submitted"], row["signature"])) for d, valid in available]
            close = [(d, valid, ref, submitted) for d, valid, ref, submitted in close
                     if ref <= 4 or submitted <= 4]
            possible_sources = {(d["epoch"], d["serial"]) for d, _, _, _ in close}
            if possible_sources_by_frame is not None:
                possible_sources_by_frame[row["frame"]] = possible_sources
            candidates = [(d, ref) for d, valid, ref, submitted in close if valid and ref <= 4 and submitted <= 4]
            if not candidates or len({d["epoch"] for d, _, _, _ in close}) != 1:
                continue
            # Reverse history preserves the live probe's newest-first tie breaking.
            matched, _ = min(reversed(candidates), key=lambda pair: pair[1])
            serial = matched["serial"] if len({d["serial"] for d, _, _, _ in close}) == 1 else 0
            matches[row["frame"]] = (matched, serial, possible_sources)
    return matches


def final_input_commit(rows, events):
    """Bind actual target IO to the editor's applied value and its successful commit."""
    intent = events["final_pointer_begin"]
    control = intent.get("control")
    if (control not in {"lamp_distance", "sun_altitude"}
            or any(key not in intent for key in ("wanted_mouse_x", "wanted_mouse_y", "control_value"))):
        raise ValueError("missing final input target evidence")
    inputs = [r for r in rows if r["event"] == "input_consumed" and r.get("mouse_down")
              and intent["ms"] < r["ms"] < events["release_begin"]["ms"]
              and r.get("control") == control
              and abs(r["mouse_x"] - intent["wanted_mouse_x"]) <= 0.5
              and abs(r["mouse_y"] - intent["wanted_mouse_y"]) <= 0.5]
    applied = [(io, r) for io in inputs for r in rows if r["event"] == "editor_state"
               and r["input_seq"] == io["input_seq"] and r["epoch"] == io["epoch"]
               and io["ms"] < r["ms"] < events["release_begin"]["ms"]
               and r["control"] == control and r["dirty"]
               and r["control_value"] != io["control_value"]
               and r["control_value"] != intent["control_value"]]
    if not applied:
        raise ValueError("missing final input admission and applied control change")
    io, editor = min(applied, key=lambda pair: pair[1]["ms"])
    value = editor["control_value"]
    begin = None
    for row in rows:
        if row["event"] == "commit_begin":
            begin = row
        elif row["event"] in {"commit_end", "commit_deferred"}:
            if (row["event"] == "commit_end" and begin is not None and editor["ms"] < begin["ms"] < row["ms"]
                    and row["epoch"] > begin["epoch"] >= editor["epoch"]
                    and begin.get("control") == row.get("control") == control
                    and begin.get("control_value") == row.get("control_value") == value):
                if (events["final_presented"].get("target_epoch") != row["epoch"]
                        or any(events[e].get("control") != control or events[e].get("control_value") != value
                               for e in ("release_return", "final_presented"))):
                    raise ValueError("final input commit disagrees with released control/epoch")
                return io, editor, row
            begin = None
    raise ValueError("missing successful commit of final input's applied value")


def commit_coverage(commit, draws, desktop, matches, possible_sources):
    """Describe recorded boundaries, without inferring a dropped frame or its cause."""
    epoch = commit["epoch"]
    recorded = [d for d in draws.values() if d["epoch"] == epoch]
    submitted = [d for d in recorded if not d["overridden"]]
    swapped_frames = {r["frame"] for r in desktop}
    swapped = [d for d in submitted if d["frame"] in swapped_frames]
    possible = sum(any(e == epoch for e, _ in sources) for sources in possible_sources.values())
    matched = [m for m in matches.values() if m[0]["epoch"] == epoch]
    if matched:
        coverage = "observed"
    elif not recorded:
        coverage = "no_recorded_draw"
    elif not submitted:
        coverage = "only_overridden_draws"
    elif not swapped:
        coverage = "no_recorded_swap"
    elif possible:
        coverage = "possible_identity_only"
    else:
        coverage = "unmatched_desktop"
    return {
        "coverage": coverage,
        "draw_frames": len(recorded),
        "unoverridden_draw_frames": len(submitted),
        "swapped_frames": len(swapped),
        "possible_observations": possible,
        "matched_observations": len(matched),
        "unique_source_observations": sum(bool(m[1]) for m in matched),
        "first_draw_after_commit_ms": min(d["ms"] for d in recorded) - commit["ms"] if recorded else None,
    }


def observation_costs(draws, desktop, observer_ends):
    """Pair costs within each frame; swap wait and uninstrumented work are excluded."""
    phases = {}
    for row in desktop:
        phase = row["phase"]
        group = phases.setdefault(phase, {"costs": [], "times": []})
        costs = (draws[row["frame"]]["instrument_ms"], row["ms"] - row["capture_begin_ms"],
                 observer_ends[row["frame"]] - row["ms"])
        if any(not math.isfinite(c) or c < 0 for c in costs):
            raise ValueError("invalid observer cost boundary")
        group["costs"].append(sum(costs))
        group["times"].append(row["ms"])
    return {
        phase: {
            "frames": len(group["costs"]),
            "accounted_observer_ms": distribution(group["costs"]),
            "capture_interval_ms": distribution([b - a for a, b in zip(group["times"], group["times"][1:])]),
        }
        for phase, group in phases.items()
    }


def summarize(rows):
    if not rows or any(not isinstance(r.get("ms"), (int, float)) for r in rows):
        raise ValueError("missing timestamps")
    if any(b["ms"] < a["ms"] for a, b in zip(rows, rows[1:])):
        raise ValueError("non-monotonic trace")
    desktop = [r for r in rows if r["event"] == "desktop"]
    if not desktop or any(not r["ok"] or r["fallback"] or r["backend"] <= 0 for r in desktop):
        raise ValueError("missing native desktop evidence or active GPU backend/fallback")
    contexts = [r for r in rows if r["event"] == "context"]
    if len(contexts) != 1 or not contexts[0].get("gl_vendor") or not contexts[0].get("gl_renderer"):
        raise ValueError("missing actual GL context identity")
    if contexts[0].get("evidence_version") != 2:
        raise ValueError("incomplete presentation evidence: version 2 input/editor/submission records required")
    renderer = contexts[0]["gl_renderer"].lower()
    if any(name in renderer for name in ("software", "llvmpipe", "softpipe", "gdi generic")):
        raise ValueError("software GL renderer is not native GPU evidence")
    draws = {r["frame"]: r for r in rows if r["event"] == "draw"}
    possible_sources_by_frame = {}
    matches = associate_desktop(rows, possible_sources_by_frame)
    delay_input = next((r for r in rows if r["event"] == "delay_input_begin"), None)
    if delay_input is None:
        raise ValueError("incomplete sensitivity experiment")
    input_epoch = delay_input["epoch"]
    old_draws = [r for r in draws.values() if r["ms"] < delay_input["ms"]]
    if not old_draws:
        raise ValueError("missing old canvas reference")
    old_picture = old_draws[-1]["reference"]
    held = [r for r in desktop if r["holding_old"] and draws[r["frame"]]["epoch"] > input_epoch]
    if len(held) < 2 or any(r["new_picture"] for r in held):
        raise ValueError("delayed-canvas sensitivity was not demonstrated")
    # Independently verify pixels, not just the C++ verdict or upload counter. The shared canvas
    # drew the new source, while the composed desktop still contained the saved OLD picture.
    for r in held:
        frame = draws[r["frame"]]
        if (distance(frame["reference"], frame["drawn"]) > 4
                or not frame["overridden"] or distance(old_picture, frame["submitted"]) > 4
                or distance(frame["reference"], r["signature"]) <= 8
                or distance(old_picture, r["signature"]) > 4):
            raise ValueError("sensitivity pixels do not establish a stale composed canvas")
    if max(draws[r["frame"]]["uploads"] for r in held) <= delay_input["uploads"]:
        raise ValueError("sensitivity did not exercise advancing uploads")
    events = {r["event"]: r for r in rows if r["event"] not in {"draw", "desktop", "input_consumed", "observer_end"}}
    if "final_presented" not in events or "input_begin" not in events or not events.get("artifacts", {}).get("ok"):
        raise ValueError("incomplete scene/drag/final experiment")
    required = {"input_return", "scene_presented", "delay_input_return", "delay_presented", "steady_begin", "steady_end",
                "drag_begin", "drag_input", "final_pointer_begin", "release_begin", "release_return"}
    if not required <= events.keys():
        raise ValueError("incomplete scene/drag/final experiment")
    commits = [r for r in rows if r["event"] == "commit_end"]
    observed = {}
    for r in desktop:
        epoch = matches[r["frame"]][0]["epoch"] if r["frame"] in matches else 0
        if epoch and epoch not in observed:
            observed[epoch] = r
    per_commit = [
        {
            "epoch": c["epoch"],
            "phase": c["phase"],
            "injected_delay": c["phase"] == "delayed_scene_change",
            "observed_upper_ms": observed[c["epoch"]]["ms"] - c["ms"] if c["epoch"] in observed else None,
            **commit_coverage(c, draws, desktop, matches, possible_sources_by_frame),
        }
        for c in commits
    ]
    # The test helper may return after composition has already happened. Use recorded pixel
    # identity rather than the time the coroutine armed its waiting predicate.
    scene_epoch = events["input_return"]["target_epoch"]
    final_io, final_editor, final_commit = final_input_commit(rows, events)
    final_epoch = final_commit["epoch"]
    if (scene_epoch <= events["input_begin"]["epoch"] or
            final_epoch <= events["final_pointer_begin"]["epoch"] or
            not all(any(c["epoch"] == epoch for c in commits) for epoch in (scene_epoch, final_epoch))):
        raise ValueError("input did not establish distinct committed scene identities")
    def old_before(event):
        earlier = [r for r in draws.values() if r["ms"] < events[event]["ms"]]
        if not earlier:
            raise ValueError("missing old canvas reference")
        return earlier[-1]["reference"]

    def is_new(r, epoch, old):
        match = matches.get(r["frame"])
        return (match is not None and match[0]["epoch"] == epoch
                and distance(match[0]["reference"], old) > 8
                and distance(r["signature"], old) > 8)

    scene_old = old_before("input_begin")
    final_old = old_before("drag_begin")
    scene = [r for r in desktop if r["phase"] == "scene_change"
             and events["input_begin"]["ms"] <= r["ms"] <= events["scene_presented"]["ms"]
             and is_new(r, scene_epoch, scene_old)]
    final = [r for r in desktop if final_commit["ms"] <= r["capture_begin_ms"] <= r["ms"] <= events["final_presented"]["ms"]
             and is_new(r, final_epoch, final_old)]
    if not scene or not final:
        raise ValueError("no independently matched changed/final picture")
    delay_epoch = events["delay_input_return"]["target_epoch"]
    hold_until = max(draws[r["frame"]]["hold_until_ms"] for r in held)
    last_override = max(r["ms"] for r in draws.values() if r["overridden"])
    recovered = [r for r in desktop if r["phase"] == "delayed_scene_change" and not r["holding_old"]
                 and r["capture_begin_ms"] >= hold_until
                 and held[-1]["ms"] < r["ms"] <= events["delay_presented"]["ms"]
                 and r["frame"] in matches and matches[r["frame"]][0]["ms"] >= hold_until
                 and matches[r["frame"]][0]["ms"] > last_override
                 and is_new(r, delay_epoch, old_picture)]
    if delay_epoch <= input_epoch or not any(c["epoch"] == delay_epoch for c in commits) or not recovered:
        raise ValueError("missing delayed-target recovery after sensitivity hold")
    steady = [r for r in desktop if r["phase"] == "steady" and r["frame"] in matches
              and matches[r["frame"]][0]["epoch"] == delay_epoch
              and events["steady_begin"]["ms"] <= r["ms"] <= events["steady_end"]["ms"]]
    duration = (events["steady_end"]["ms"] - events["steady_begin"]["ms"]) / 1000
    if duration <= 0 or len(steady) < 2 or steady[-1]["ms"] <= steady[0]["ms"]:
        raise ValueError("missing valid steady observation interval")
    drag_io = [r for r in rows if r["event"] == "input_consumed" and r["phase"] == "drag"
               and r["mouse_down"] and events["drag_begin"]["ms"] <= r["ms"] < events["final_pointer_begin"]["ms"]]
    if (len({(r["mouse_x"], r["mouse_y"]) for r in drag_io}) < 2
            or not any(c["phase"] == "drag" and drag_io[0]["ms"] <= c["ms"] < events["final_pointer_begin"]["ms"]
                       for c in commits)):
        raise ValueError("missing admitted pressed-and-moving drag input/commit")
    useful = []
    seen_sources = set()
    steady_frames = {r["frame"] for r in steady}
    for r in desktop:
        if r["frame"] in steady_frames:
            source, serial, _ = matches[r["frame"]]
            identity = (source["epoch"], source["serial"])
            if not useful:
                useful.append(r)
            elif (identity not in seen_sources and serial
                  and distance(source["reference"], matches[useful[-1]["frame"]][0]["reference"]) > 8
                  and distance(r["signature"], useful[-1]["signature"]) > 8):
                useful.append(r)
        # Preserve history across ALL phases, including observations without a match.
        # Any possible source may already have appeared; later resolving it is not new.
        seen_sources.update(possible_sources_by_frame.get(r["frame"], set()))
    uploads = [r for r in rows if r["event"] == "upload_bench"]
    if len(uploads) != 14 or any(not r["valid"] for r in uploads):
        raise ValueError("incomplete or invalid fenced full-upload experiment")
    if (any(type(r["staged"]) is not bool for r in uploads)
            or sum(r["staged"] for r in uploads) != 7
            or any(a["staged"] == b["staged"] for a, b in zip(uploads, uploads[1:]))):
        raise ValueError("upload experiment requires seven interleaved samples per path")
    if len({(r["epoch"], r["checksum"], r["width"], r["height"]) for r in uploads}) != 1:
        raise ValueError("upload comparison did not retain the same source frame")
    text_events = [r for r in rows if r["event"] == "input_consumed" and r["phase"] == "scene_change"
                   and r.get("characters")]
    release_events = [r for r in rows if r["event"] == "input_consumed" and r["phase"] == "release"
                      and not r["mouse_down"] and r["ms"] >= events["release_begin"]["ms"]]
    if not text_events or not release_events:
        raise ValueError("missing actual text/button input admission evidence")
    input_ms = text_events[0]["ms"]
    release_ms = release_events[0]["ms"]
    scene_commit = next(c for c in commits if c["epoch"] == scene_epoch)
    if not events["input_begin"]["ms"] <= input_ms < scene_commit["ms"]:
        raise ValueError("missing causal scene input/commit boundary")
    first_draws = [r for r in draws.values() if r["epoch"] == scene_epoch and
                   not r["overridden"] and distance(r["reference"], r["submitted"]) <= 4 and
                   has_signal(r["reference"]) and has_signal(r["drawn"]) and
                   distance(r["reference"], r["drawn"]) <= 4 and
                   distance(r["reference"], scene_old) > 8 and distance(r["drawn"], scene_old) > 8]
    if not first_draws:
        raise ValueError("missing independently matched canvas draw")
    first_draw = first_draws[0]
    swaps = [r for r in desktop if r["frame"] == first_draw["frame"]]
    if not swaps:
        raise ValueError("missing causal draw/swap boundary")
    observer_ends = {r["frame"]: r["ms"] for r in rows if r["event"] == "observer_end"}
    if any(r["frame"] not in observer_ends for r in desktop):
        raise ValueError("missing observer cost boundary")
    initial = events.get("initial_commit_end")
    initial_observations = [r for r in desktop if initial and r["frame"] in matches
                            and matches[r["frame"]][0]["epoch"] == initial["epoch"]]
    return {
        "post_initial_commit_first_observed_upper_ms": (initial_observations[0]["ms"] - initial["ms"]
                                                        if initial_observations else None),
        "boundary": "composed desktop observation upper bound; excludes physical scanout",
        "scene_input_to_observed_upper_ms": scene[0]["ms"] - input_ms,
        "scene_gesture_to_observed_upper_ms": scene[0]["ms"] - events["input_begin"]["ms"],
        "scene_input_to_draw_observed_upper_ms": first_draw["ms"] - input_ms,
        "scene_input_to_swap_return_ms": swaps[0]["swap_return_ms"] - input_ms,
        "release_to_final_observed_upper_ms": max(0, final[0]["ms"] - release_ms),
        "final_committed_epoch": final_epoch,
        "final_input_to_commit_ms": final_commit["ms"] - final_io["ms"],
        "final_visible_before_release": final[0]["ms"] < release_ms,
        "commits": per_commit,
        "unobserved_epochs": [c["epoch"] for c in per_commit if c["observed_upper_ms"] is None],
        "observed_commit_upper_ms": distribution([c["observed_upper_ms"] for c in per_commit if c["observed_upper_ms"] is not None and not c["injected_delay"]]),
        "desktop_observations": len(desktop),
        "matched_observations": len(matches),
        "frozen_observations_with_new_source": len(held),
        "steady_distinct_matched_sources": len({(matches[r["frame"]][0]["epoch"], matches[r["frame"]][1]) for r in steady if matches[r["frame"]][1]}),
        "steady_meaningfully_changed_pictures_per_second": max(0, len(useful) - 1) / duration,
        "reference_and_readback_instrument_ms": distribution([r["instrument_ms"] for r in draws.values()]),
        "desktop_capture_instrument_ms": distribution([r["ms"] - r["capture_begin_ms"] for r in desktop]),
        "association_and_evidence_instrument_ms": distribution([observer_ends[r["frame"]] - r["ms"] for r in desktop]),
        "observation_by_phase": observation_costs(draws, desktop, observer_ends),
        "upload_ms": {
            path: {
                metric: distribution([r[metric] for r in uploads if r["staged"] == staged])
                for metric in ("scale_ms", "quantize_ms", "submit_ms", "complete_ms")
            }
            for path, staged in (("staged", True), ("client_memory", False))
        },
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("traces", nargs="+", type=Path)
    args = parser.parse_args()
    results = []
    for path in args.traces:
        rows = [json.loads(line) for line in path.read_text().splitlines()]
        results.append({"trace": str(path), **summarize(rows)})
    print(json.dumps(results, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
