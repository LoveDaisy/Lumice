"""Timing policy boundaries and real pytest duration-report attribution."""
from __future__ import annotations

import json
import os
import subprocess
import sys
import time
from pathlib import Path

import pytest

import check_test_durations as ctd

SCRIPTS = Path(__file__).resolve().parents[3] / "scripts"
JOB = "E2E Slow (Ubuntu x86_64)"


def entry(test_id="t.py::slow", seconds=40, job=JOB):
    return {"id": test_id, "job": job, "ci_seconds": seconds, "reason": "guards accumulated statistical bias"}


def phase_budget(phase="tests", limit=500, **extra):
    return {"job": JOB, "phase": phase, "max_seconds": limit, "reason": "wall-clock target", **extra}


@pytest.mark.parametrize("seconds,warns,fails", [(60, False, False), (60.001, True, False),
                                                  (160, True, False), (160.001, False, True)])
def test_registered_threshold_boundaries(seconds, warns, fails):
    result = ctd.check(JOB, {"t.py::slow": seconds}, [entry()])
    assert bool(result.errors) == fails
    assert bool(result.warnings) == warns


@pytest.mark.parametrize("seconds,fails", [(180, False), (180.001, True)])
def test_absolute_ceiling_applies_even_with_a_large_baseline(seconds, fails):
    result = ctd.check(JOB, {"t.py::slow": seconds}, [entry(seconds=100)])
    assert bool(result.errors) == fails


@pytest.mark.parametrize("seconds,fails", [(30, False), (30.001, True), (181, True)])
def test_unregistered_test_ceiling(seconds, fails):
    result = ctd.check(JOB, {"new.py::test_big": seconds}, [])
    assert bool(result.errors) == fails
    if fails:
        assert "unregistered-test ceiling" in result.errors[0]
        skeleton = result.errors[0].split("register justified work: ")[1]
        assert json.loads(skeleton)["ci_seconds"] >= seconds


def test_registration_is_job_local_and_shared_fixtures_obey_the_same_caps():
    result = ctd.check(JOB, {"x.py::<fixture:heavy>": 31}, [entry("x.py::<fixture:heavy>", 40, "other")])
    assert result.errors


def test_skipped_and_missing_registered_tests_are_not_catastrophic():
    result = ctd.check(JOB, {"t.py::slow": 0}, [entry(), entry("missing")])
    assert not result.errors
    assert "absent" in result.warnings[0]


def write_registry(tmp_path, **updates):
    path = tmp_path / "registry.json"
    path.write_text(json.dumps({"version": 6, "entries": [], "phase_budgets": [], **updates}))
    return path


@pytest.mark.parametrize("updates", [
    {"version": 5}, {"entries": [entry(), entry()]}, {"entries": [entry(seconds=0)]},
    {"entries": [entry(seconds=True)]}, {"entries": [entry(seconds=float("nan"))]},
    {"entries": [{**entry(), "reason": "TODO"}]}, {"entries": [{**entry(), "note": "obsolete"}]},
    {"phase_budgets": [phase_budget(machine_factor={})]},
    {"phase_budgets": [phase_budget(members=["tests", "tests"])]},
    {"phase_budgets": [phase_budget(per_miss={})]},
])
def test_malformed_and_obsolete_registry_shapes_fail_closed(tmp_path, updates):
    with pytest.raises(ctd.RegistryError):
        ctd.load_registry(write_registry(tmp_path, **updates))


def test_real_registry_is_minimal_and_keeps_no_normalization_table():
    path = ctd.DEFAULT_REGISTRY
    entries, budgets = ctd.load_registry(path)
    assert entries and budgets
    # Keep a substantial reduction from v5's 53,079 bytes while allowing real
    # hosted workloads to be registered instead of hidden by the 30s ceiling.
    assert path.stat().st_size < 53079 // 2
    text = path.read_text()
    assert "machine_factor" not in text and "60 days" not in text
    assert max(len(b["reason"]) for b in budgets) < 150


def test_phase_and_aggregate_overruns_warn_even_far_above_target():
    result = ctd.check_phases(JOB, {"build": 10000, "tests": 10}, [
        phase_budget("build", 20), phase_budget("tests", 10),
        phase_budget("total", 25, members=["build", "tests"]),
    ])
    assert not result.errors and len(result.warnings) == 2
    assert [r[-1] for r in result.rows] == ["WARN", "OK", "WARN"]
    assert result.rows[-1][2] == 10010


def test_missing_and_unknown_phase_evidence_remains_an_error():
    result = ctd.check_phases(JOB, {"typo": 1}, [phase_budget()])
    assert len(result.errors) == 2
    assert any("missing reports" in error for error in result.errors)


@pytest.mark.parametrize("payload", [
    {"phase": "tests", "seconds": 1, "exit_code": 2},
    {"phase": "tests", "seconds": float("nan"), "exit_code": 0},
    {"phase": "tests", "seconds": -1, "exit_code": 0},
])
def test_bad_phase_reports_are_not_timing_warnings(tmp_path, payload):
    path = tmp_path / "phase.json"
    path.write_text(json.dumps(payload))
    with pytest.raises(ValueError):
        ctd.load_phase_reports([path])


def test_duplicate_phase_and_cache_reports_are_rejected(tmp_path):
    path = tmp_path / "phase.json"
    path.write_text(json.dumps({"phase": "tests", "seconds": 1, "exit_code": 0}))
    with pytest.raises(ValueError, match="duplicate"):
        ctd.load_phase_reports([path, path])
    path.write_text(json.dumps({"phase": "build", "tool": "ccache", "misses": 1, "preprocessed_hits": 0}))
    with pytest.raises(ValueError, match="duplicate"):
        ctd.load_cache_reports([path, path])


def test_reports_merge_by_maximum_not_worker_seconds(tmp_path):
    a, b = tmp_path / "a.json", tmp_path / "b.json"
    a.write_text(json.dumps({"test": 10, "fixture": 20}))
    b.write_text(json.dumps({"test2": 15, "fixture": 30}))
    assert ctd.load_reports([a, b]) == {"test": 10, "test2": 15, "fixture": 30}


@pytest.mark.parametrize("seconds,exit_code", [(60.1, 0), (160.1, 1), (180.1, 1)])
def test_cli_annotations_exit_codes_and_same_summary_table(tmp_path, capsys, seconds, exit_code):
    report, phase, summary = (tmp_path / name for name in ("durations.json", "phase.json", "summary.md"))
    report.write_text(json.dumps({"t.py::slow": seconds}))
    phase.write_text(json.dumps({"phase": "tests", "seconds": 10000, "exit_code": 0}))
    registry = write_registry(tmp_path, entries=[entry()], phase_budgets=[phase_budget()])
    summary.write_text("previous evidence\n")
    assert ctd.main(["--job", JOB, "--report", str(report), "--phase-report", str(phase),
                     "--registry", str(registry), "--summary", str(summary)]) == exit_code
    output = capsys.readouterr().out
    assert "::warning::phase" in output
    assert ("::error::" in output) == bool(exit_code)
    text = summary.read_text()
    assert text.startswith("previous evidence\n")
    rows = [line for line in output.splitlines() if line.startswith("|")]
    assert len(rows) == 4 and all(line in text for line in rows)


def test_cli_unregistered_over_30_seconds_is_red(tmp_path, capsys):
    report = tmp_path / "durations.json"
    report.write_text(json.dumps({"new": 30.01}))
    registry = write_registry(tmp_path)
    assert ctd.main(["--job", JOB, "--report", str(report), "--registry", str(registry)]) == 1
    assert "::error::" in capsys.readouterr().out


def test_cli_missing_report_fails_closed(tmp_path, capsys):
    assert ctd.main(["--job", JOB, "--report", str(tmp_path / "absent")]) == 1
    assert "cannot read duration report" in capsys.readouterr().out


# --- the plugin, from a real pytest session ---------------------------------

PROBE = '''
import time, pytest

@pytest.fixture(scope="module")
def shared():
    time.sleep(0.4)

@pytest.mark.parametrize("i", range(3))
def test_uses_shared(shared, i):
    pass

@pytest.fixture
def per_test():
    time.sleep(0.3)

def test_heavy_setup(per_test):
    pass

def test_skipped():
    pytest.skip("not on this runner")
'''


def run_probe(tmp_path: Path, *extra: str) -> subprocess.CompletedProcess:
    (tmp_path / "test_probe.py").write_text(PROBE, encoding="utf-8")
    # An in-repo basetemp must not inherit the enclosing pytest config or nodeid root.
    (tmp_path / "pytest.ini").write_text("[pytest]\n", encoding="utf-8")
    env = {**os.environ, "PYTHONPATH": str(SCRIPTS)}
    return subprocess.run(
        [sys.executable, "-m", "pytest", "-c", "pytest.ini", "-q", "-p", "no:cacheprovider", "-p", "duration_report_plugin",
         *extra, "test_probe.py"],
        cwd=tmp_path, env=env, capture_output=True, text=True, check=False,
    )


def test_plugin_writes_setup_inclusive_totals_with_shared_fixtures_split_out(tmp_path):
    result = run_probe(tmp_path, "--duration-report=out.json")
    assert result.returncode == 0, result.stdout + result.stderr
    data = json.loads((tmp_path / "out.json").read_text(encoding="utf-8"))
    assert set(data) == {
        "test_probe.py::test_uses_shared[0]",
        "test_probe.py::test_uses_shared[1]",
        "test_probe.py::test_uses_shared[2]",
        "test_probe.py::test_heavy_setup",
        "test_probe.py::test_skipped",
        "test_probe.py::<fixture:shared>",
    }
    assert data["test_probe.py::<fixture:shared>"] >= 0.4
    assert all(data[f"test_probe.py::test_uses_shared[{i}]"] < 0.2 for i in range(3))
    assert data["test_probe.py::test_heavy_setup"] >= 0.3  # function-scoped setup stays on the test
    assert data["test_probe.py::test_skipped"] < 0.2


def test_plugin_is_inert_without_the_option(tmp_path):
    result = run_probe(tmp_path)
    assert result.returncode == 0, result.stdout + result.stderr
    assert sorted(p.name for p in tmp_path.iterdir() if p.suffix == ".json") == []


def test_plugin_under_xdist_writes_one_complete_file(tmp_path):
    pytest.importorskip("xdist")
    result = run_probe(tmp_path, "--duration-report=out.json", "-n", "2")
    assert result.returncode == 0, result.stdout + result.stderr
    data = json.loads((tmp_path / "out.json").read_text(encoding="utf-8"))
    assert len([k for k in data if "<fixture:" not in k]) == 5
    assert data["test_probe.py::<fixture:shared>"] >= 0.4
    assert all(data[f"test_probe.py::test_uses_shared[{i}]"] < 0.2 for i in range(3))


KILL_PROBE = '''
import time

import pytest


@pytest.mark.parametrize("i", range(4))
def test_slow(i):
    time.sleep(2)
'''


def test_plugin_leaves_a_parseable_report_behind_when_the_session_is_killed(tmp_path):
    # The disposal rule for an over-budget step reads the per-test durations
    # first; a report written only at session finish is gone exactly when the
    # step was killed for being over budget. The plugin rewrites the file after
    # every report, so a SIGKILL mid-session must leave the finished tests'
    # entries behind, in a complete (atomically replaced) file.
    (tmp_path / "test_kill_probe.py").write_text(KILL_PROBE, encoding="utf-8")
    (tmp_path / "pytest.ini").write_text("[pytest]\n", encoding="utf-8")
    env = {**os.environ, "PYTHONPATH": str(SCRIPTS)}
    proc = subprocess.Popen(
        [sys.executable, "-m", "pytest", "-c", "pytest.ini", "-q", "-p", "no:cacheprovider", "-p", "duration_report_plugin",
         "--duration-report=out.json", "test_kill_probe.py"],
        cwd=tmp_path, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    report = tmp_path / "out.json"
    deadline = time.monotonic() + 60
    while not report.exists() and time.monotonic() < deadline:
        time.sleep(0.1)
    assert report.exists(), "the plugin wrote nothing before the first test finished"
    assert proc.poll() is None, "the probe session finished before it could be killed mid-run"
    proc.kill()
    proc.wait(timeout=30)
    data = json.loads(report.read_text(encoding="utf-8"))
    assert "test_kill_probe.py::test_slow[0]" in data
    assert "test_kill_probe.py::test_slow[3]" not in data


def test_skip_phase_omits_direct_and_aggregate_budgets():
    budgets = [
        {"job": JOB, "phase": "e2e-slow-correctness", "max_seconds": 600, "reason": "parallel pool"},
        {"job": JOB, "phase": "e2e-slow-performance", "max_seconds": 270, "reason": "serial pool"},
        {
            "job": JOB,
            "phase": "e2e-slow",
            "members": ["e2e-slow-correctness", "e2e-slow-performance"],
            "max_seconds": 780,
            "reason": "combined",
        },
    ]
    without_skip = ctd.check_phases(JOB, {"e2e-slow-correctness": 200.0}, budgets)
    assert any("e2e-slow-performance" in err for err in without_skip.errors)

    with_skip = ctd.check_phases(
        JOB, {"e2e-slow-correctness": 200.0}, budgets, skip_phases={"e2e-slow-performance"}
    )
    assert not with_skip.errors
    assert [row[1] for row in with_skip.rows] == ["e2e-slow-correctness"]
