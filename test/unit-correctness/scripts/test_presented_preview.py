"""An observation distribution must retain missing epochs and reject incomplete evidence."""

import importlib.util
from pathlib import Path

import pytest

_SPEC = importlib.util.spec_from_file_location(
    "analyze_presented_preview",
    Path(__file__).resolve().parents[3] / "scripts/analyze_presented_preview.py",
)
_MODULE = importlib.util.module_from_spec(_SPEC)
_SPEC.loader.exec_module(_MODULE)


def evidence():
    blue = [20, 20, 140] * (32 * 24)
    green = [20, 140, 20] * (32 * 24)
    yellow = [140, 140, 20] * (32 * 24)

    def draw(frame, ms, epoch, picture):
        return dict(event="draw", ms=ms, frame=frame, epoch=epoch, uploads=epoch,
                    instrument_ms=1, reference=picture, drawn=picture)

    def capture(frame, ms, epoch, picture, phase, holding=False):
        return dict(event="desktop", ms=ms, frame=frame, ok=True, fallback=0, backend=1,
                    phase=phase, holding_old=holding, new_picture=not holding,
                    matched_epoch=epoch, matched_serial=frame + 1,
                    capture_begin_ms=ms - 0.5, swap_return_ms=ms - 0.75, signature=picture)

    rows = [dict(event="start", ms=0, epoch=1, uploads=0),
            dict(event="context", ms=0.1, gl_vendor="test", gl_renderer="Native GPU"),
            draw(-1, 0.5, 1, [140, 20, 20] * (32 * 24)),
            dict(event="input_begin", ms=1, uploads=0, epoch=1),
            dict(event="input_consumed", ms=1.5, phase="scene_change", characters=[53], mouse_down=False),
            dict(event="commit_end", ms=2, epoch=2, phase="scene_change"),
            draw(0, 3, 2, blue), capture(0, 4, 2, blue, "scene_change"),
            dict(event="input_return", ms=4.5, target_epoch=2),
            dict(event="delay_input_begin", ms=5, epoch=2, uploads=2),
            dict(event="commit_end", ms=6, epoch=3, phase="delayed_scene_change"),
            draw(1, 7, 3, green), capture(1, 8, 2, blue, "delayed_scene_change", True),
            draw(2, 9, 3, green), capture(2, 10, 2, blue, "delayed_scene_change", True),
            draw(3, 21, 3, green), capture(3, 22, 3, green, "delayed_scene_change"),
            dict(event="steady_begin", ms=23), dict(event="steady_end", ms=24),
            dict(event="commit_end", ms=25, epoch=4, phase="drag"),
            dict(event="final_pointer_begin", ms=25.5, epoch=4),
            dict(event="release_begin", ms=26),
            dict(event="input_consumed", ms=26.5, phase="release", characters=[], mouse_down=False),
            dict(event="commit_end", ms=27, epoch=5, phase="release"),
            draw(4, 28, 5, yellow), capture(4, 29, 5, yellow, "release"),
            dict(event="release_return", ms=29.5, target_epoch=5),
            dict(event="final_presented", ms=30), dict(event="artifacts", ms=30.5, ok=True)]
    rows += [dict(event="upload_bench", ms=31 + i, valid=True, staged=i % 2 == 0,
                  scale_ms=1, quantize_ms=2, submit_ms=3, complete_ms=4, epoch=1, checksum=20, width=1024, height=512) for i in range(14)]
    rows += [dict(event="observer_end", ms=r["ms"] + 0.1, frame=r["frame"])
             for r in rows if r["event"] == "desktop"]
    return sorted(rows, key=lambda r: r["ms"])


def test_missing_commits_remain_visible_next_to_distribution():
    result = _MODULE.summarize(evidence())
    assert result["unobserved_epochs"] == [4]
    assert result["observed_commit_upper_ms"]["n"] == 2
    assert result["frozen_observations_with_new_source"] == 2


def test_stale_pixels_with_advancing_uploads_cannot_pass_sensitivity():
    rows = evidence()
    next(r for r in rows if r.get("holding_old"))["new_picture"] = True
    with pytest.raises(ValueError, match="sensitivity"):
        _MODULE.summarize(rows)


def test_missing_completion_or_gpu_boundary_refuses_summary():
    with pytest.raises(ValueError, match="incomplete"):
        _MODULE.summarize([r for r in evidence() if r["event"] != "final_presented"])
    rows = evidence()
    next(r for r in rows if r["event"] == "desktop")["fallback"] = 1
    with pytest.raises(ValueError, match="fallback"):
        _MODULE.summarize(rows)
    rows = evidence()
    rows[-1]["valid"] = False
    with pytest.raises(ValueError, match="fenced"):
        _MODULE.summarize(rows)


def test_sensitivity_rechecks_pixels_instead_of_trusting_verdict():
    rows = evidence()
    held = next(r for r in rows if r.get("holding_old"))
    held["signature"] = [20, 140, 20] * (32 * 24)
    # The counter/verdict still claim the old picture. The raw pixels contradict that claim.
    with pytest.raises(ValueError, match="sensitivity pixels"):
        _MODULE.summarize(rows)


def test_upload_arms_require_the_same_retained_frame():
    rows = evidence()
    rows[-1]["checksum"] += 1
    with pytest.raises(ValueError, match="same source"):
        _MODULE.summarize(rows)


def test_input_clock_uses_admitted_io_and_first_pixels_not_helper_return():
    result = _MODULE.summarize(evidence())
    assert result["scene_input_to_observed_upper_ms"] == 2.5
    assert result["scene_gesture_to_observed_upper_ms"] == 3
    assert result["scene_input_to_draw_observed_upper_ms"] == 1.5
    assert result["scene_input_to_swap_return_ms"] == 1.75
    assert result["release_to_final_observed_upper_ms"] == 2.5


def test_noop_input_cannot_become_a_new_scene_from_accumulation_noise():
    rows = evidence()
    next(r for r in rows if r["event"] == "input_begin")["epoch"] = 2
    with pytest.raises(ValueError, match="distinct committed"):
        _MODULE.summarize(rows)


@pytest.mark.parametrize("failure", ["negative_backend", "missing_context", "software"])
def test_invalid_gpu_evidence_is_refused_independently(failure):
    rows = evidence()
    if failure == "negative_backend":
        next(r for r in rows if r["event"] == "desktop")["backend"] = -1
    elif failure == "missing_context":
        rows = [r for r in rows if r["event"] != "context"]
    else:
        next(r for r in rows if r["event"] == "context")["gl_renderer"] = "llvmpipe"
    with pytest.raises(ValueError, match="backend|context|renderer"):
        _MODULE.summarize(rows)
