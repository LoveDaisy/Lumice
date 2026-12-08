"""Slow-hit accounting and byte-exact main/branch CLI output on warm reports."""
import json
from pathlib import Path
import subprocess
import sys

import pytest
import check_test_durations as checker

ROOT = Path(__file__).resolve().parents[3]
# Build seconds and counters from runs 48046368941 / 48059254793, respectively.
READINGS = [("macOS ARM64", 12.967, 45.242, 1, 477),
            ("Ubuntu x86_64", 10.703, 25.168, 1, 472), ("Ubuntu ARM64", 1.678, 12.224, 0, 269),
            ("Windows MSVC x86_64", 68.234, 68.234, 1, 0)]


@pytest.mark.parametrize("job,warm,slow,misses,hits", READINGS)
def test_real_readings_and_boundaries(job, warm, slow, misses, hits):
    _, budgets = checker.load_registry(ROOT / "test/duration_registry.json")
    budget = next(b for b in budgets if b["job"] == job and b["phase"] == "build")
    tool = "sccache" if job.startswith("Windows") else "ccache"
    rate = budget["per_miss"]["max_seconds_per_preprocessed_hit"]
    limit = budget["per_miss"]["overhead_seconds"] + budget["per_miss"]["max_seconds_per_miss"] * misses + rate * hits
    for seconds, count, fails in [(slow, hits, False), (limit, hits, False), (limit + .001, hits, True),
                                  (slow, 0, job == "macOS ARM64"), (warm, 0, False)]:
        report = {"build": {"tool": tool, "misses": misses, "preprocessed_hits": count}}
        errors, notices, _ = checker.check_phases(job, {"build": seconds}, [budget], cache_reports=report)
        assert bool(errors) == fails
        if count:
            line = (errors or notices)[0]
            assert f"{rate:g}s/preprocessed hit x {hits} preprocessed hits = {limit:g}s" in line
            assert " s/miss" not in line
    if hits:
        abundant = {"build": {"tool": tool, "misses": misses, "preprocessed_hits": 100000}}
        errors, _, _ = checker.check_phases(job, {"build": budget["max_seconds"] + 1}, [budget], cache_reports=abundant)
        assert len(errors) == 1 and "outer bound" in errors[0] and " s/miss" not in errors[0]


@pytest.mark.parametrize("job,warm,slow,misses,hits", READINGS)
def test_zero_hit_cli_identity(tmp_path, main_checker, job, warm, slow, misses, hits):
    if main_checker is None:
        pytest.skip("frozen pre-v5 main source absent from shallow history")
    budget = next(b for b in checker.load_registry(ROOT / "test/duration_registry.json")[1] if b["job"] == job and b["phase"] == "build")
    tool = "sccache" if job.startswith("Windows") else "ccache"
    phase, cache, registry = (tmp_path / name for name in ("build.json", "cache.json", "registry.json"))
    phase.write_text(json.dumps({"phase": "build", "seconds": warm, "exit_code": 0}))
    argv = ["--job", job, "--phase-report", str(phase), "--cache-report", str(cache), "--registry", str(registry)]
    results = []
    for script, version in [(main_checker.__file__, 4), (ROOT / "scripts/check_test_durations.py", 5)]:
        cache.write_text(json.dumps({"phase": "build", "tool": tool, "misses": misses,
                                    **({"preprocessed_hits": 0} if version == 5 else {})}))
        registry.write_text(json.dumps({"version": version, "entries": [], "phase_budgets": [budget]}))
        if version == 4:
            data = json.loads(registry.read_text())
            del data["phase_budgets"][0]["per_miss"]["max_seconds_per_preprocessed_hit"]
            registry.write_text(json.dumps(data))
        run = subprocess.run([sys.executable, str(script), *argv], capture_output=True)
        assert run.returncode == 0, run.stdout
        results.append((run.stdout, run.stderr))
    assert results[0] == results[1]


@pytest.mark.parametrize("value", [None, -1, True, 1.5, "2", float("nan"), float("inf")])
def test_slow_hit_fields_are_required_and_validated(tmp_path, value):
    _, budgets = checker.load_registry(ROOT / "test/duration_registry.json")
    budget = next(b for b in budgets if "per_miss" in b)
    report = {"phase": "build", "tool": "ccache", "misses": 1, "preprocessed_hits": value}
    budget["per_miss"]["max_seconds_per_preprocessed_hit"] = value
    if value is None:
        del report["preprocessed_hits"]
        del budget["per_miss"]["max_seconds_per_preprocessed_hit"]
    path = tmp_path / "bad.json"
    path.write_text(json.dumps(report))
    with pytest.raises(ValueError, match="preprocessed_hits"):
        checker.load_cache_reports([path])
    path.write_text(json.dumps({"version": 5, "entries": [], "phase_budgets": [budget]}))
    if value == 1.5:
        checker.load_registry(path)  # Fractional seconds are legal; fractional counts are not.
        return
    with pytest.raises(checker.RegistryError, match="max_seconds_per_preprocessed_hit"):
        checker.load_registry(path)
