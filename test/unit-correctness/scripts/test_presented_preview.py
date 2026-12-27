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


def picture(rgb):
    return [value + x for _ in range(24) for x in range(32) for value in rgb]


def evidence():
    blue = picture([20, 20, 140])
    green = picture([20, 140, 20])
    yellow = picture([140, 140, 20])

    def draw(frame, ms, epoch, picture):
        return dict(event="draw", ms=ms, frame=frame, serial=frame + 1, epoch=epoch, uploads=epoch,
                    instrument_ms=1, reference=picture, drawn=picture,
                    submitted=blue if frame in (1, 2) else picture, overridden=frame in (1, 2),
                    hold_until_ms=20 if epoch == 3 else 0)

    def capture(frame, ms, epoch, picture, phase, holding=False, gap=0.5):
        return dict(event="desktop", ms=ms, frame=frame, ok=True, fallback=0, backend=1,
                    phase=phase, holding_old=holding, new_picture=not holding,
                    matched_epoch=epoch, matched_serial=frame + 1,
                    capture_begin_ms=ms - gap, swap_return_ms=ms - 1.5 * gap, signature=picture)

    rows = [dict(event="start", ms=0, epoch=1, uploads=0),
            dict(event="context", ms=0.1, gl_vendor="test", gl_renderer="Native GPU", evidence_version=2),
            draw(-1, 0.5, 1, picture([140, 20, 20])),
            capture(-1, 0.9, 1, picture([140, 20, 20]), "warmup", gap=0.1),
            dict(event="input_begin", ms=1, uploads=0, epoch=1),
            dict(event="input_consumed", ms=1.5, phase="scene_change", characters=[53], mouse_down=False),
            dict(event="commit_end", ms=2, epoch=2, phase="scene_change"),
            draw(0, 3, 2, blue), capture(0, 4, 2, blue, "scene_change"),
            dict(event="input_return", ms=4.5, target_epoch=2),
            dict(event="scene_presented", ms=4.6),
            dict(event="delay_input_begin", ms=5, epoch=2, uploads=2),
            dict(event="commit_end", ms=6, epoch=3, phase="delayed_scene_change"),
            draw(1, 7, 3, green), capture(1, 8, 2, blue, "delayed_scene_change", True),
            draw(2, 9, 3, green), capture(2, 10, 2, blue, "delayed_scene_change", True),
            dict(event="delay_input_return", ms=10.5, target_epoch=3),
            draw(3, 21, 3, green), capture(3, 22, 3, green, "delayed_scene_change"),
            dict(event="delay_presented", ms=22.5),
            dict(event="steady_begin", ms=23), dict(event="steady_end", ms=24),
            draw(5, 23.1, 3, green), capture(5, 23.3, 3, green, "steady", gap=0.05),
            draw(6, 23.4, 3, green), capture(6, 23.95, 3, green, "steady", gap=0.05),
            dict(event="drag_begin", ms=24.1),
            dict(event="input_consumed", ms=24.2, phase="drag", mouse_down=True, mouse_x=10, mouse_y=20),
            dict(event="input_consumed", ms=24.3, phase="drag", mouse_down=True, mouse_x=20, mouse_y=20),
            dict(event="drag_input", ms=24.4),
            dict(event="commit_end", ms=25, epoch=4, phase="drag"),
            dict(event="final_pointer_begin", ms=25.5, epoch=4, control="lamp_distance", control_value=40,
                 wanted_mouse_x=80, wanted_mouse_y=20),
            dict(event="input_consumed", ms=25.7, phase="drag", input_seq=50, epoch=4,
                 mouse_down=True, mouse_x=80, mouse_y=20, control="lamp_distance", control_value=40),
            dict(event="editor_state", ms=25.8, input_seq=50, epoch=4, control="lamp_distance",
                 control_value=10, dirty=True),
            dict(event="release_begin", ms=26),
            dict(event="input_consumed", ms=26.5, phase="release", characters=[], mouse_down=False),
            dict(event="commit_begin", ms=26.8, epoch=4, control="lamp_distance", control_value=10),
            dict(event="commit_end", ms=27, epoch=5, phase="release", control="lamp_distance", control_value=10),
            draw(4, 28, 5, yellow), capture(4, 29, 5, yellow, "release"),
            dict(event="release_return", ms=29.5, target_epoch=5, control="lamp_distance", control_value=10),
            dict(event="final_presented", ms=30, target_epoch=5, control="lamp_distance", control_value=10),
            dict(event="artifacts", ms=30.5, ok=True)]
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


@pytest.mark.parametrize("phase", ["scene_change", "release"])
@pytest.mark.parametrize("failure", ["blank", "coloured_clear", "old", "undrawn", "wrong_source", "ambiguous"])
def test_pixel_verdicts_cannot_override_raw_witnesses(phase, failure):
    rows = evidence()
    sample = next(r for r in rows if r["event"] == "desktop" and r["phase"] == phase)
    draw = next(r for r in rows if r["event"] == "draw" and r["frame"] == sample["frame"])
    old = next(r for r in rows if r["event"] == "draw" and r["frame"] == (-1 if phase == "scene_change" else 3))
    if failure == "blank":
        sample["signature"] = [26] * (32 * 24 * 3)
    elif failure == "coloured_clear":
        draw["reference"] = draw["drawn"] = draw["submitted"] = sample["signature"] = [20, 140, 20] * (32 * 24)
    elif failure == "old":
        sample["signature"] = old["reference"]
    elif failure == "undrawn":
        draw["drawn"] = old["reference"]
    elif failure == "wrong_source":
        draw["reference"] = old["reference"]
    else:
        old["reference"] = old["drawn"] = sample["signature"]
    # All reported epoch/serial/new_picture verdicts still claim a successful new frame.
    with pytest.raises(ValueError, match="changed/final picture|sensitivity pixels"):
        _MODULE.summarize(rows)


@pytest.mark.parametrize("phase", ["scene_change", "release"])
@pytest.mark.parametrize("weak_boundary", ["reference", "desktop"])
def test_early_weak_change_is_skipped_before_genuine_picture(phase, weak_boundary):
    rows = evidence()
    sample = next(r for r in rows if r["event"] == "desktop" and r["phase"] == phase)
    draw = next(r for r in rows if r["event"] == "draw" and r["frame"] == sample["frame"])
    old = next(r for r in rows if r["event"] == "draw" and r["frame"] == (-1 if phase == "scene_change" else 3))
    # Either the source or the observation fails the change threshold; both remain
    # within the 4 RMS association tolerance. Identity alone is insufficient.
    draw["reference"] = draw["drawn"] = draw["submitted"] = [v + (6 if weak_boundary == "reference" else 10) for v in old["reference"]]
    sample["signature"] = [v + (9 if weak_boundary == "reference" else 7) for v in old["reference"]]
    sample["new_picture"] = False
    later_draw = dict(draw, frame=20, serial=21, ms=draw["ms"] + 0.2,
                      reference=[v + 20 for v in old["reference"]], drawn=[v + 20 for v in old["reference"]],
                      submitted=[v + 20 for v in old["reference"]])
    later = dict(sample, frame=20, matched_serial=21, ms=sample["ms"] + 0.4,
                 signature=later_draw["reference"], new_picture=True,
                 capture_begin_ms=sample["capture_begin_ms"] + 0.4,
                 swap_return_ms=sample["swap_return_ms"] + 0.4)
    rows.extend([later_draw, later, dict(event="observer_end", frame=20, ms=later["ms"] + 0.1)])
    if phase == "scene_change":
        for r in rows:
            if r.get("holding_old"):
                r["signature"] = later_draw["reference"]
            if r["event"] == "draw" and r["overridden"]:
                r["submitted"] = later_draw["reference"]
    rows.sort(key=lambda r: r["ms"])
    result = _MODULE.summarize(rows)
    metric = "scene_input_to_observed_upper_ms" if phase == "scene_change" else "release_to_final_observed_upper_ms"
    assert result[metric] == pytest.approx(2.9)
    assert result["final_visible_before_release"] is False


def test_future_draw_cannot_retroactively_match_or_obscure_a_sample():
    rows = evidence()
    scene = next(r for r in rows if r["event"] == "draw" and r["frame"] == 0)
    # A future epoch repeats these pixels. It cannot make the earlier sample ambiguous.
    rows.append(dict(scene, frame=20, serial=21, epoch=9, ms=50))
    assert _MODULE.summarize(rows)["scene_input_to_observed_upper_ms"] == 2.5
    # Conversely the future draw cannot rescue a scene lacking any actual earlier draw.
    scene["ms"] = 49
    rows.sort(key=lambda r: r["ms"])
    with pytest.raises(ValueError, match="causal draw"):
        _MODULE.summarize(rows)


@pytest.mark.parametrize("phase", ["scene_change", "release"])
def test_another_prior_epoch_makes_otherwise_new_pixels_ambiguous(phase):
    rows = evidence()
    sample = next(r for r in rows if r["event"] == "desktop" and r["phase"] == phase)
    draw = next(r for r in rows if r["event"] == "draw" and r["frame"] == sample["frame"])
    # The pre-input/pre-drag image remains distinct. Only the historical identity
    # collision makes these new pixels unusable as an acknowledgement.
    rows.append(dict(draw, frame=20, serial=21, epoch=99, ms=draw["ms"] - 0.3))
    rows.append(dict(sample, frame=20, ms=draw["ms"] - 0.1,
                     swap_return_ms=draw["ms"] - 0.175, capture_begin_ms=draw["ms"] - 0.15))
    rows.append(dict(event="observer_end", frame=20, ms=draw["ms"] - 0.05))
    rows.sort(key=lambda r: r["ms"])
    with pytest.raises(ValueError, match="changed/final picture"):
        _MODULE.summarize(rows)


def test_qualified_final_before_button_up_is_retained():
    rows = evidence()
    release = next(r for r in rows if r["event"] == "input_consumed" and r["phase"] == "release")
    release["ms"] = 29.2
    rows.sort(key=lambda r: r["ms"])
    result = _MODULE.summarize(rows)
    assert result["release_to_final_observed_upper_ms"] == 0
    assert result["final_visible_before_release"] is True


@pytest.mark.parametrize("failure, message", [
    ("recovery", "recovery"), ("steady", "steady"), ("steady_unmatched", "steady"), ("steady_stale", "steady"),
    ("steady_duration", "steady"), ("drag", "incomplete"), ("drag_io", "drag input"),
    ("drag_unpressed", "drag input"), ("drag_stationary", "drag input"),
    ("one_path", "interleaved"), ("unbalanced", "interleaved"), ("grouped", "interleaved"),
])
def test_incomplete_experiment_refuses_summary(failure, message):
    rows = evidence()
    if failure == "recovery":
        rows = [r for r in rows if r.get("frame") != 3]
    elif failure in ("steady", "steady_unmatched", "steady_stale"):
        for r in rows:
            if r["event"] == "desktop" and r["phase"] == "steady":
                if failure == "steady_unmatched":
                    r["signature"] = [26] * (32 * 24 * 3)
                elif failure == "steady_stale":
                    r["signature"] = picture([20, 20, 140])
        if failure == "steady":
            rows = [r for r in rows if not (r["event"] == "desktop" and r["phase"] == "steady")]
    elif failure == "steady_duration":
        next(r for r in rows if r["event"] == "steady_end")["ms"] = 23
        rows.sort(key=lambda r: r["ms"])
    elif failure == "drag":
        rows = [r for r in rows if not (r.get("phase") == "drag" or r["event"].startswith("drag"))]
    elif failure.startswith("drag_"):
        for r in rows:
            if r["event"] == "input_consumed" and r["phase"] == "drag":
                if failure == "drag_unpressed":
                    r["mouse_down"] = False
                elif failure == "drag_stationary":
                    r["mouse_x"] = 10
        if failure == "drag_io":
            rows = [r for r in rows if not (r["event"] == "input_consumed" and r["phase"] == "drag")]
    else:
        uploads = [r for r in rows if r["event"] == "upload_bench"]
        for i, r in enumerate(uploads):
            r["staged"] = True if failure == "one_path" else (i < 7 if failure == "grouped" else i != 13)
    with pytest.raises(ValueError, match=message + "|final input"):
        _MODULE.summarize(rows)


@pytest.mark.parametrize("failure", [
    "missing_io", "wrong_position", "released", "unchanged_value", "wrong_sequence", "clean_editor",
    "pending_drag_commit", "begin_before_apply", "wrong_commit_value", "deferred", "wrong_final_epoch",
    "changed_after_release", "wrong_released_control",
])
def test_final_picture_requires_applied_target_io_and_its_commit(failure):
    rows = evidence()
    io = next(r for r in rows if r.get("input_seq") == 50 and r["event"] == "input_consumed")
    editor = next(r for r in rows if r["event"] == "editor_state")
    begin = next(r for r in rows if r["event"] == "commit_begin")
    commit = next(r for r in rows if r["event"] == "commit_end" and r["epoch"] == 5)
    if failure == "missing_io":
        rows.remove(io)
    elif failure == "wrong_position":
        io["mouse_x"] = 20
    elif failure == "released":
        io["mouse_down"] = False
    elif failure == "unchanged_value":
        editor["control_value"] = 40
    elif failure == "wrong_sequence":
        editor["input_seq"] = 49
    elif failure == "clean_editor":
        editor["dirty"] = False
    elif failure == "pending_drag_commit":
        # The previous drag can commit after the helper requests teleport, but
        # before the target IO is admitted. A newer epoch does not prove final input.
        begin["ms"], commit["ms"], commit["phase"] = 25.55, 25.6, "drag"
    elif failure == "begin_before_apply":
        begin["ms"] = 25.75
    elif failure == "wrong_commit_value":
        commit["control_value"] = 40
    elif failure == "deferred":
        commit["event"] = "commit_deferred"
    elif failure == "wrong_final_epoch":
        next(r for r in rows if r["event"] == "final_presented")["target_epoch"] = 6
    elif failure == "changed_after_release":
        next(r for r in rows if r["event"] == "release_return")["control_value"] = 40
    else:
        next(r for r in rows if r["event"] == "release_return")["control"] = "sun_altitude"
    rows.sort(key=lambda r: r["ms"])
    with pytest.raises(ValueError, match="final input"):
        _MODULE.summarize(rows)


def test_final_epoch_comes_from_successful_commit_not_release_prediction():
    rows = evidence()
    next(r for r in rows if r["event"] == "release_return")["target_epoch"] = 0
    rows.extend([
        dict(event="commit_begin", ms=26.1, epoch=4, control="lamp_distance", control_value=10),
        dict(event="commit_deferred", ms=26.2, epoch=4, control="lamp_distance", control_value=10),
    ])
    rows.sort(key=lambda r: r["ms"])
    result = _MODULE.summarize(rows)
    assert result["final_committed_epoch"] == 5
    assert result["final_input_to_commit_ms"] == pytest.approx(1.3)


@pytest.mark.parametrize("damage", ["drawn", "submitted", "both"])
def test_covered_sources_cannot_rescue_invalid_post_hold_draw(damage):
    rows = evidence()
    recovery = next(r for r in rows if r["event"] == "draw" and r["frame"] == 3)
    old = next(r for r in rows if r["event"] == "draw" and r["frame"] == 0)["reference"]
    for field in (["drawn", "submitted"] if damage == "both" else [damage]):
        recovery[field] = old
    with pytest.raises(ValueError, match="recovery"):
        _MODULE.summarize(rows)


def test_source_that_never_reached_swap_is_not_a_presentation_candidate():
    rows = evidence()
    held = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 2)
    held["signature"] = next(r for r in rows if r["event"] == "draw" and r["frame"] == 2)["reference"]
    assert 2 not in _MODULE.associate_desktop(rows)
    # Nor may a valid-looking draw without a recorded swap rescue the bad recovery.
    source = next(r for r in rows if r["event"] == "draw" and r["frame"] == 3)
    rows.append(dict(source, frame=20, serial=21, ms=20.5))
    source["drawn"] = source["submitted"] = picture([20, 20, 140])
    rows.sort(key=lambda r: r["ms"])
    assert 3 not in _MODULE.associate_desktop(rows)


def test_compositor_lag_can_match_a_real_post_hold_submission():
    rows = evidence()
    source = next(r for r in rows if r["event"] == "draw" and r["frame"] == 3)
    rows.extend([
        dict(source, frame=20, serial=21, ms=22.1, drawn=picture([20, 20, 140]), submitted=picture([20, 20, 140])),
        dict(next(r for r in rows if r["event"] == "desktop" and r["frame"] == 3),
             frame=20, ms=22.4, capture_begin_ms=22.3, swap_return_ms=22.2),
        dict(event="observer_end", frame=20, ms=22.45),
    ])
    rows.sort(key=lambda r: r["ms"])
    assert _MODULE.associate_desktop(rows)[20][0]["frame"] == 3
    _MODULE.summarize(rows)


@pytest.mark.parametrize("same_serial", [True, False])
def test_static_source_with_opposite_capture_noise_has_zero_useful_throughput(same_serial):
    rows = evidence()
    green = picture([20, 140, 20])
    for r in rows:
        if r["event"] == "draw" and r["epoch"] == 3 and same_serial:
            r["serial"] = 99
        if r["event"] == "desktop" and r["phase"] == "steady":
            r["signature"] = [v + (3 if r["frame"] == 5 else -3) for v in green]
    assert _MODULE.summarize(rows)["steady_meaningfully_changed_pictures_per_second"] == 0


@pytest.mark.parametrize("source_delta, desktop_delta, repeated_identity, rate", [
    (7, 10, False, 0), (10, 7, False, 0), (20, 20, True, 0), (20, 20, False, 1000),
])
def test_useful_throughput_needs_new_source_and_both_pixel_changes(source_delta, desktop_delta, repeated_identity, rate):
    rows = evidence()
    green = picture([20, 140, 20])
    for r in rows:
        if repeated_identity and r["event"] == "draw" and r["epoch"] == 3:
            r["serial"] = 99
        if r["event"] == "draw" and r["frame"] == 6:
            r["reference"] = r["drawn"] = r["submitted"] = [v + source_delta for v in green]
        if r["event"] == "desktop" and r["frame"] == 6:
            r["signature"] = [v + desktop_delta for v in green]
    assert _MODULE.summarize(rows)["steady_meaningfully_changed_pictures_per_second"] == pytest.approx(rate)


def test_returning_to_an_already_seen_source_does_not_add_useful_throughput():
    rows = evidence()
    green = picture([20, 140, 20])
    for r in rows:
        if r["event"] == "draw" and r["epoch"] == 3:
            r["serial"] = 100
            if r["frame"] == 6:
                r["serial"] = 200
                r["reference"] = r["drawn"] = r["submitted"] = [v + 20 for v in green]
        if r["event"] == "desktop" and r["frame"] == 6:
            r["signature"] = [v + 20 for v in green]
    source = next(r for r in rows if r["event"] == "draw" and r["frame"] == 5)
    sample = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 5)
    rows.extend([
        dict(source, frame=20, ms=23.96),
        dict(sample, frame=20, ms=23.99, swap_return_ms=23.97, capture_begin_ms=23.98),
        dict(event="observer_end", frame=20, ms=23.995),
    ])
    rows.sort(key=lambda r: r["ms"])
    assert _MODULE.summarize(rows)["steady_meaningfully_changed_pictures_per_second"] == 1000


@pytest.mark.parametrize("ambiguous_recovery", [False, True])
def test_recovery_source_reappearing_after_steady_baseline_is_not_new(ambiguous_recovery):
    rows = evidence()
    green = picture([20, 140, 20])
    for r in rows:
        if r["event"] == "draw" and r["frame"] in (5, 6):
            r["reference"] = r["drawn"] = r["submitted"] = [v + (20 if r["frame"] == 5 else 40) for v in green]
        if r["event"] == "desktop" and r["frame"] == 5:
            r["signature"] = [v + 20 for v in green]
        if r["event"] == "desktop" and r["frame"] == 6:
            r["matched_serial"] = 4
        if r["event"] == "draw" and r["frame"] == 4:
            r["serial"] = 8
    if ambiguous_recovery:
        recovery = next(r for r in rows if r["event"] == "draw" and r["frame"] == 3)
        sample = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 3)
        pixels = [v + 3 for v in green]
        rows.extend([
            dict(recovery, frame=20, serial=100, ms=20.1, reference=pixels, drawn=pixels, submitted=pixels),
            dict(sample, frame=20, ms=20.4, swap_return_ms=20.2, capture_begin_ms=20.3),
            dict(event="observer_end", frame=20, ms=20.45),
        ])
        next(r for r in rows if r["event"] == "desktop" and r["frame"] == 6)["signature"] = [v - 3 for v in green]
        rows.sort(key=lambda r: r["ms"])
    matches = _MODULE.associate_desktop(rows)
    assert matches[3][1] == (0 if ambiguous_recovery else 4)
    assert matches[5][1] == 6
    assert matches[6][0]["frame"] == 3
    assert _MODULE.summarize(rows)["steady_meaningfully_changed_pictures_per_second"] == 0


@pytest.mark.parametrize("witness", ["reference", "submitted", "invalid_draw", "conflicting_epoch"])
def test_presteady_possible_source_without_a_match_cannot_later_count_as_new(witness):
    rows = evidence()
    source = next(r for r in rows if r["event"] == "draw" and r["frame"] == 5)
    sample = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 5)
    green = source["reference"]
    prior = dict(source, frame=20, serial=200, ms=20.1,
                 reference=[v + 26 for v in green], drawn=[v + 26 for v in green],
                 submitted=[v + 23 for v in green])
    if witness == "reference":
        prior["reference"], prior["drawn"], prior["submitted"] = prior["submitted"], prior["submitted"], prior["reference"]
    elif witness == "invalid_draw":
        prior["drawn"] = [v + 80 for v in green]
    elif witness == "conflicting_epoch":
        prior["reference"] = prior["drawn"] = prior["submitted"] = [v + 21 for v in green]
        rows.extend([
            dict(prior, frame=21, epoch=99, serial=200, ms=20.5),
            dict(sample, frame=21, phase="delayed_scene_change", ms=20.8,
                 signature=prior["reference"], swap_return_ms=20.6, capture_begin_ms=20.7),
            dict(event="observer_end", frame=21, ms=20.85),
        ])
    rows.extend([
        prior,
        dict(sample, frame=20, phase="delayed_scene_change", ms=20.4,
             signature=[v + 21 for v in green], swap_return_ms=20.2, capture_begin_ms=20.3),
        dict(event="observer_end", frame=20, ms=20.45),
    ])
    source["reference"] = source["drawn"] = source["submitted"] = sample["signature"] = [v + 40 for v in green]
    later = next(r for r in rows if r["event"] == "draw" and r["frame"] == 6)
    later["serial"] = 200
    later["reference"] = later["drawn"] = later["submitted"] = [v + 60 for v in green]
    next(r for r in rows if r["event"] == "desktop" and r["frame"] == 6)["signature"] = later["reference"]
    rows.sort(key=lambda r: r["ms"])
    possible = {}
    matches = _MODULE.associate_desktop(rows, possible)
    unmatched = 21 if witness == "conflicting_epoch" else 20
    assert unmatched not in matches
    assert (3, 200) in possible[unmatched]
    assert matches[6][1] == 200
    assert _MODULE.summarize(rows)["steady_meaningfully_changed_pictures_per_second"] == 0


def test_source_identity_includes_epoch_when_serials_are_reused():
    rows = evidence()
    for r in rows:
        if r["event"] == "draw" and r["frame"] in (-1, 6):
            r["serial"] = 200
        if r["event"] == "draw" and r["frame"] == 6:
            r["reference"] = r["drawn"] = r["submitted"] = picture([40, 160, 40])
        if r["event"] == "desktop" and r["frame"] == 6:
            r["signature"] = picture([40, 160, 40])
    assert _MODULE.summarize(rows)["steady_meaningfully_changed_pictures_per_second"] == 1000


@pytest.mark.parametrize("duration_ms", [2000, 4000])
@pytest.mark.parametrize("all_new", [False, True])
def test_sustained_useful_changes_count_once_over_the_full_measured_interval(duration_ms, all_new):
    rows = evidence()
    source = next(r for r in rows if r["event"] == "draw" and r["frame"] == 5)
    sample = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 5)
    rows = [r for r in rows if r.get("frame") not in (5, 6)]
    for r in rows:
        if r["ms"] >= 24:
            for key in ("ms", "capture_begin_ms", "swap_return_ms"):
                if key in r:
                    r[key] += duration_ms - 1
    # First sample is a baseline, then three genuinely new useful sources. Repeats,
    # stale recovery, unchanged pixels, and a previously ambiguous serial add none.
    sequence = [(100, 20), (101, 40), (101, 40), (4, 0), (102, 40), (102, 50), (103, 60), (104, 80)]
    if all_new:
        sequence = [(100 + i, i * 10) for i in range(8)]
    for i, (serial, offset) in enumerate(sequence):
        ms = 23 + 100 + i * (duration_ms - 200) / (len(sequence) - 1)
        pixels = [v + offset for v in source["reference"]]
        rows.extend([
            dict(source, frame=30 + i, serial=serial, ms=ms, reference=pixels, drawn=pixels, submitted=pixels),
            dict(sample, frame=30 + i, ms=ms + 40, signature=pixels,
                 swap_return_ms=ms + 20, capture_begin_ms=ms + 30),
            dict(event="observer_end", frame=30 + i, ms=ms + 41),
        ])
    rows.sort(key=lambda r: r["ms"])
    assert _MODULE.summarize(rows)["steady_meaningfully_changed_pictures_per_second"] == pytest.approx((7 if all_new else 3) / (duration_ms / 1000))


def test_any_source_in_an_earlier_ambiguity_is_already_seen():
    rows = evidence()
    green = picture([20, 140, 20])
    for r in rows:
        if r["event"] == "draw" and r["epoch"] == 3:
            r["serial"] = 200 if r["frame"] == 5 else 100
            if r["frame"] == 6:
                r["reference"] = r["drawn"] = r["submitted"] = [v + 20 for v in green]
        if r["event"] == "desktop" and r["frame"] == 6:
            r["signature"] = [v + 20 for v in green]
    # Baseline could already be source 100. Different-looking pixels later resolving
    # source 100 must not inflate the number of newly delivered source identities.
    assert _MODULE.summarize(rows)["steady_meaningfully_changed_pictures_per_second"] == 0


def test_legacy_trace_cannot_fabricate_missing_causal_evidence():
    rows = evidence()
    next(r for r in rows if r["event"] == "context").pop("evidence_version")
    with pytest.raises(ValueError, match="version 2"):
        _MODULE.summarize(rows)


@pytest.mark.parametrize("submitted_delta", [-4, 0])
@pytest.mark.parametrize("old_witness", ["submitted", "reference", "invalid_draw"])
def test_desktop_needs_joint_agreement_and_either_prior_witness_vetoes(submitted_delta, old_witness):
    rows = evidence()
    final = next(r for r in rows if r["event"] == "draw" and r["frame"] == 4)
    sample = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 4)
    yellow = final["reference"]
    final["submitted"] = [v + submitted_delta for v in yellow]
    sample["signature"] = [v + 1 for v in yellow]
    old = dict(final, frame=20, serial=21, epoch=4, ms=25.2,
               reference=[v + 6 for v in yellow], drawn=[v + 6 for v in yellow],
               submitted=[v + 3 for v in yellow])
    if old_witness == "reference":
        old["reference"], old["drawn"], old["submitted"] = old["submitted"], old["submitted"], old["reference"]
    elif old_witness == "invalid_draw":
        old["drawn"] = [v + 30 for v in yellow]
    # Both desktop captures are unchanged, although their reported epochs differ.
    rows.extend([old, dict(sample, frame=20, ms=25.4, phase="drag", swap_return_ms=25.25, capture_begin_ms=25.3),
                 dict(event="observer_end", frame=20, ms=25.45)])
    rows.sort(key=lambda r: r["ms"])
    possible = {}
    assert 4 not in _MODULE.associate_desktop(rows, possible)
    assert (4, 21) in possible[4]
    with pytest.raises(ValueError, match="changed/final picture"):
        _MODULE.summarize(rows)


def test_reference_agreement_alone_cannot_supply_a_candidate():
    rows = evidence()
    final = next(r for r in rows if r["event"] == "draw" and r["frame"] == 4)
    sample = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 4)
    final["submitted"] = [v - 4 for v in final["reference"]]
    sample["signature"] = [v + 1 for v in final["reference"]]
    with pytest.raises(ValueError, match="changed/final picture"):
        _MODULE.summarize(rows)


def test_submitted_only_possible_source_is_seen_before_later_resolution():
    rows = evidence()
    source = next(r for r in rows if r["event"] == "draw" and r["frame"] == 5)
    sample = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 5)
    green = source["reference"]
    # The earlier desktop could be serial 200 via submitted pixels only. Its later
    # reference and desktop change >8, but resolving that serial is not a new source.
    prior = dict(source, frame=20, serial=200, ms=23.01,
                 reference=[v + 6 for v in green], drawn=[v + 6 for v in green],
                 submitted=[v + 3 for v in green])
    sample["signature"] = [v + 1 for v in green]
    later = next(r for r in rows if r["event"] == "draw" and r["frame"] == 6)
    later["serial"] = 200
    later["reference"] = later["drawn"] = later["submitted"] = [v + 20 for v in green]
    next(r for r in rows if r["event"] == "desktop" and r["frame"] == 6)["signature"] = later["reference"]
    rows.extend([prior, dict(sample, frame=20, ms=23.05, swap_return_ms=23.02, capture_begin_ms=23.03),
                 dict(event="observer_end", frame=20, ms=23.06)])
    rows.sort(key=lambda r: r["ms"])
    association = _MODULE.associate_desktop(rows)[5]
    assert association[1] == 0
    assert (3, 200) in association[2]
    assert _MODULE.summarize(rows)["steady_meaningfully_changed_pictures_per_second"] == 0


@pytest.mark.parametrize("admitted_ms", [0.8, 2, 2.5, 4.2])
def test_scene_text_must_be_admitted_before_its_commit(admitted_ms):
    rows = evidence()
    next(r for r in rows if r["event"] == "input_consumed" and r.get("characters"))["ms"] = admitted_ms
    rows.sort(key=lambda r: r["ms"])
    with pytest.raises(ValueError, match="causal scene input/commit"):
        _MODULE.summarize(rows)


@pytest.mark.parametrize("boundary", ["scene_commit", "final_commit", "draw_swap", "swap_capture", "capture_end"])
def test_reordered_commit_draw_swap_capture_is_refused(boundary):
    rows = evidence()
    sample = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 0)
    if boundary.endswith("commit"):
        epoch, ms = (2, 3.1) if boundary == "scene_commit" else (5, 28.1)
        next(r for r in rows if r["event"] == "commit_end" and r["epoch"] == epoch)["ms"] = ms
    elif boundary == "draw_swap":
        sample["swap_return_ms"] = 2.9
    elif boundary == "swap_capture":
        sample["capture_begin_ms"] = 3.1
    else:
        sample["ms"] = 3.4
    rows.sort(key=lambda r: r["ms"])
    with pytest.raises(ValueError, match="causal"):
        _MODULE.summarize(rows)


def test_epoch_ambiguous_observation_marks_every_possible_source_seen():
    rows = evidence()
    source = next(r for r in rows if r["event"] == "draw" and r["frame"] == 5)
    sample = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 5)
    green = source["reference"]
    rows.extend([
        dict(source, frame=20, epoch=2, serial=900, ms=23.31,
             reference=[v + 26 for v in green], drawn=[v + 26 for v in green], submitted=[v + 23 for v in green]),
        dict(source, frame=21, serial=200, ms=23.32,
             reference=[v + 20 for v in green], drawn=[v + 20 for v in green], submitted=[v + 20 for v in green]),
        dict(sample, frame=20, ms=23.315, swap_return_ms=23.311, capture_begin_ms=23.312,
             signature=[v + 21 for v in green]),
        dict(event="observer_end", frame=20, ms=23.316),
        dict(sample, frame=21, ms=23.35, swap_return_ms=23.33, capture_begin_ms=23.34,
             signature=[v + 21 for v in green]),
        dict(event="observer_end", frame=21, ms=23.36),
    ])
    later = next(r for r in rows if r["event"] == "draw" and r["frame"] == 6)
    later["serial"] = 200
    later["reference"] = later["drawn"] = later["submitted"] = [v + 40 for v in green]
    next(r for r in rows if r["event"] == "desktop" and r["frame"] == 6)["signature"] = later["reference"]
    rows.sort(key=lambda r: r["ms"])
    possible = {}
    assert 21 not in _MODULE.associate_desktop(rows, possible)
    assert possible[21] == {(2, 900), (3, 200)}
    assert _MODULE.summarize(rows)["steady_meaningfully_changed_pictures_per_second"] == 0


def test_coverage_distinguishes_absent_draw_from_unidentified_desktop():
    result = _MODULE.summarize(evidence())
    commits = {r["epoch"]: r for r in result["commits"]}
    assert commits[4]["coverage"] == "no_recorded_draw"
    assert commits[4]["draw_frames"] == 0
    assert commits[4]["first_draw_after_commit_ms"] is None
    assert commits[3]["coverage"] == "observed"
    assert commits[3]["draw_frames"] == 5
    assert commits[3]["unoverridden_draw_frames"] == 3
    assert commits[3]["swapped_frames"] == 3
    assert commits[3]["possible_observations"] == 3
    assert commits[3]["matched_observations"] == 3
    assert commits[3]["unique_source_observations"] == 1
    assert commits[3]["first_draw_after_commit_ms"] == 1


def test_coverage_uses_replayed_identity_instead_of_recorded_match_claim():
    rows = evidence()
    # A real submitted draw with no matching desktop must not be called a missing draw.
    draw = next(r for r in rows if r["event"] == "draw" and r["frame"] == 5).copy()
    draw.update(frame=50, serial=50, epoch=4, ms=25.1)
    capture = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 5).copy()
    capture.update(frame=50, ms=25.4, swap_return_ms=25.2, capture_begin_ms=25.3,
                   signature=picture([200, 20, 180]), matched_epoch=4, matched_serial=50)
    rows.extend([draw, capture, dict(event="observer_end", frame=50, ms=25.45)])
    result = _MODULE.summarize(sorted(rows, key=lambda r: r["ms"]))
    commit = next(r for r in result["commits"] if r["epoch"] == 4)
    assert commit["coverage"] == "unmatched_desktop"
    assert commit["draw_frames"] == commit["swapped_frames"] == 1
    assert commit["possible_observations"] == commit["matched_observations"] == 0
    assert 4 in result["unobserved_epochs"]


def test_observer_cost_is_paired_per_frame_and_excludes_swap_wait():
    rows = evidence()
    next(r for r in rows if r["event"] == "draw" and r["frame"] == 5)["instrument_ms"] += 1
    next(r for r in rows if r["event"] == "observer_end" and r["frame"] == 6)["ms"] += 1
    result = _MODULE.summarize(sorted(rows, key=lambda r: r["ms"]))
    costs = result["observation_by_phase"]["steady"]
    assert costs["frames"] == 2
    # Each frame costs 2.15 ms; summing separate component p50s would give 1.15 ms.
    assert costs["accounted_observer_ms"]["p50"] == pytest.approx(2.15)
    assert costs["capture_interval_ms"]["p50"] == pytest.approx(.65)


@pytest.mark.parametrize("stage", ["no_recorded_swap", "possible_identity_only"])
def test_unobserved_coverage_retains_swap_and_ambiguity_boundaries(stage):
    rows = evidence()
    draw = next(r for r in rows if r["event"] == "draw" and r["frame"] == 5).copy()
    draw.update(frame=50, serial=50, epoch=4, ms=25.1)
    rows.append(draw)
    if stage == "possible_identity_only":
        capture = next(r for r in rows if r["event"] == "desktop" and r["frame"] == 5).copy()
        capture.update(frame=50, ms=25.4, swap_return_ms=25.2, capture_begin_ms=25.3)
        rows.extend([capture, dict(event="observer_end", frame=50, ms=25.45)])
    result = _MODULE.summarize(sorted(rows, key=lambda r: r["ms"]))
    commit = next(r for r in result["commits"] if r["epoch"] == 4)
    assert commit["coverage"] == stage
    assert commit["draw_frames"] == 1
    assert commit["matched_observations"] == commit["unique_source_observations"] == 0
    assert commit["possible_observations"] == int(stage == "possible_identity_only")
    assert 4 in result["unobserved_epochs"]


def test_only_overridden_draws_do_not_claim_submission_or_observation():
    rows = evidence()
    draws = {r["frame"]: r for r in rows if r["event"] == "draw" and r["overridden"]}
    commit = _MODULE.commit_coverage(dict(epoch=3, ms=6), draws, [], {}, {})
    assert commit["coverage"] == "only_overridden_draws"
    assert commit["draw_frames"] == 2
    assert commit["unoverridden_draw_frames"] == commit["swapped_frames"] == 0
    assert commit["matched_observations"] == commit["unique_source_observations"] == 0


@pytest.mark.parametrize("field", ["instrument_ms", "observer_end"])
def test_negative_observer_cost_is_not_reported_as_timing_evidence(field):
    rows = evidence()
    if field == "instrument_ms":
        next(r for r in rows if r["event"] == "draw")["instrument_ms"] = -1
    else:
        end = next(r for r in rows if r["event"] == "observer_end")
        end["ms"] -= .2
        rows.sort(key=lambda r: r["ms"])
    with pytest.raises(ValueError, match="observer cost boundary"):
        _MODULE.summarize(rows)
