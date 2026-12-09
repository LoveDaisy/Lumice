"""Slow-hit accounting remains part of the soft build target."""
import json
from pathlib import Path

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
        result = checker.check_phases(job, {"build": seconds}, [budget], cache_reports=report)
        assert result.errors == []
        assert bool(result.warnings) == fails
        if count:
            assert result.rows[0][3] == min(budget["max_seconds"], limit)
    if hits:
        abundant = {"build": {"tool": tool, "misses": misses, "preprocessed_hits": 100000}}
        result = checker.check_phases(job, {"build": budget["max_seconds"] + 1}, [budget], cache_reports=abundant)
        assert not result.errors and len(result.warnings) == 1
        assert result.rows[0][3] == budget["max_seconds"]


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
    path.write_text(json.dumps({"version": 6, "entries": [], "phase_budgets": [budget]}))
    if value == 1.5:
        checker.load_registry(path)  # Fractional seconds are legal; fractional counts are not.
        return
    with pytest.raises(checker.RegistryError, match="max_seconds_per_preprocessed_hit"):
        checker.load_registry(path)
