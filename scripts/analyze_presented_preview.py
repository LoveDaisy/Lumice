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
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)) / len(a))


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
    renderer = contexts[0]["gl_renderer"].lower()
    if any(name in renderer for name in ("software", "llvmpipe", "softpipe", "gdi generic")):
        raise ValueError("software GL renderer is not native GPU evidence")
    draws = {r["frame"]: r for r in rows if r["event"] == "draw"}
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
                or distance(frame["reference"], r["signature"]) <= 8
                or distance(old_picture, r["signature"]) > 4):
            raise ValueError("sensitivity pixels do not establish a stale composed canvas")
    if max(draws[r["frame"]]["uploads"] for r in held) <= delay_input["uploads"]:
        raise ValueError("sensitivity did not exercise advancing uploads")
    events = {r["event"]: r for r in rows if r["event"] not in {"draw", "desktop", "input_consumed", "observer_end"}}
    if "final_presented" not in events or "input_begin" not in events or not events.get("artifacts", {}).get("ok"):
        raise ValueError("incomplete scene/drag/final experiment")
    commits = [r for r in rows if r["event"] == "commit_end"]
    observed = {}
    for r in desktop:
        epoch = r["matched_epoch"]
        if epoch and epoch not in observed:
            observed[epoch] = r
    per_commit = [
        {
            "epoch": c["epoch"],
            "phase": c["phase"],
            "injected_delay": c["phase"] == "delayed_scene_change",
            "observed_upper_ms": observed[c["epoch"]]["ms"] - c["ms"] if c["epoch"] in observed else None,
        }
        for c in commits
    ]
    # The test helper may return after composition has already happened. Use recorded pixel
    # identity rather than the time the coroutine armed its waiting predicate.
    scene_epoch = events["input_return"]["target_epoch"]
    final_epoch = events["release_return"]["target_epoch"]
    if (scene_epoch <= events["input_begin"]["epoch"] or
            final_epoch <= events["final_pointer_begin"]["epoch"] or
            not all(any(c["epoch"] == epoch for c in commits) for epoch in (scene_epoch, final_epoch))):
        raise ValueError("input did not establish distinct committed scene identities")
    scene_old = [r for r in draws.values() if r["ms"] < events["input_begin"]["ms"]][-1]["reference"]
    scene = [r for r in desktop if r["phase"] == "scene_change" and r["matched_epoch"] == scene_epoch
             and distance(r["signature"], scene_old) > 8]
    final = [r for r in desktop if r["ms"] >= events["final_pointer_begin"]["ms"]
             and r["matched_epoch"] == final_epoch]
    if not scene or not final:
        raise ValueError("no independently matched changed/final picture")
    steady = [r for r in desktop if r["phase"] == "steady"]
    useful = []
    for r in steady:
        if r["matched_epoch"] and (not useful or distance(r["signature"], useful[-1]["signature"]) > 4):
            useful.append(r)
    duration = (events["steady_end"]["ms"] - events["steady_begin"]["ms"]) / 1000
    uploads = [r for r in rows if r["event"] == "upload_bench"]
    if len(uploads) != 14 or any(not r["valid"] for r in uploads):
        raise ValueError("incomplete or invalid fenced full-upload experiment")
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
    first_draws = [r for r in draws.values() if r["epoch"] == scene_epoch and
                   distance(r["reference"], r["drawn"]) <= 4 and distance(r["reference"], scene_old) > 8]
    if not first_draws:
        raise ValueError("missing independently matched canvas draw")
    first_draw = first_draws[0]
    swaps = [r for r in desktop if r["frame"] == first_draw["frame"]]
    observer_ends = {r["frame"]: r["ms"] for r in rows if r["event"] == "observer_end"}
    if any(r["frame"] not in observer_ends for r in desktop):
        raise ValueError("missing observer cost boundary")
    initial = events.get("initial_commit_end")
    initial_observations = [r for r in desktop if initial and r["matched_epoch"] == initial["epoch"]]
    return {
        "post_initial_commit_first_observed_upper_ms": (initial_observations[0]["ms"] - initial["ms"]
                                                        if initial_observations else None),
        "boundary": "composed desktop observation upper bound; excludes physical scanout",
        "scene_input_to_observed_upper_ms": scene[0]["ms"] - input_ms,
        "scene_gesture_to_observed_upper_ms": scene[0]["ms"] - events["input_begin"]["ms"],
        "scene_input_to_draw_observed_upper_ms": first_draw["ms"] - input_ms,
        "scene_input_to_swap_return_ms": swaps[0]["swap_return_ms"] - input_ms,
        "release_to_final_observed_upper_ms": max(0, final[0]["ms"] - release_ms),
        "final_visible_before_release": final[0]["ms"] < release_ms,
        "commits": per_commit,
        "unobserved_epochs": [c["epoch"] for c in per_commit if c["observed_upper_ms"] is None],
        "observed_commit_upper_ms": distribution([c["observed_upper_ms"] for c in per_commit if c["observed_upper_ms"] is not None and not c["injected_delay"]]),
        "desktop_observations": len(desktop),
        "matched_observations": sum(bool(r["matched_epoch"]) for r in desktop),
        "frozen_observations_with_new_source": len(held),
        "steady_distinct_matched_sources": len({(r["matched_epoch"], r["matched_serial"]) for r in steady if r["matched_epoch"] and r["matched_serial"]}),
        "steady_meaningfully_changed_pictures_per_second": max(0, len(useful) - 1) / duration,
        "reference_and_readback_instrument_ms": distribution([r["instrument_ms"] for r in draws.values()]),
        "desktop_capture_instrument_ms": distribution([r["ms"] - r["capture_begin_ms"] for r in desktop]),
        "association_and_evidence_instrument_ms": distribution([observer_ends[r["frame"]] - r["ms"] for r in desktop]),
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
