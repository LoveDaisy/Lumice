"""Regression net for `scripts/collect_cache_stats.py`.

The collector is the measurement half of the per-miss build budget: whatever it
writes into `cache-stats.json` is the number the duration checker judges the
build phase by. Every rule below is pinned red-next-to-green: a trusted count
writes a report and exits zero; an untrusted count (tool failure, unknown
statistics shape, ccache internal error) exits non-zero and writes nothing,
because a missing report fails the consumer closed while a wrong number would
fail it open.

The sccache fixture is the shape sccache 0.17.0 actually emits (its
`cache_misses` is a per-language object whose total is `counts.values().sum()`,
`PerLanguageCount::all` in its server.rs — `adv_counts` keys the same events by
compiler kind and must not be summed in).
"""
from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

import pytest

SCRIPTS = Path(__file__).resolve().parents[3] / "scripts"
sys.path.insert(0, str(SCRIPTS))

import collect_cache_stats as ccs  # noqa: E402

# Same sample texts the seed audit's own tests pin: the collector reads the
# identical ccache --print-stats shape.
CCACHE_SAMPLE = "internal_error\t0\ncache_miss\t7\nlocal_storage_write\t13\npreprocessed_cache_hit\t477"
CCACHE_INTERNAL_ERROR = "internal_error\t2\ncache_miss\t0\nlocal_storage_write\t0"

# The shape sccache 0.17.0 actually emits (its `cache_misses` is a per-language
# object whose total is `counts.values().sum()`, `PerLanguageCount::all` in its
# server.rs — `adv_counts` keys the same events by compiler kind and must not be
# summed in). The miss count echoes the real Windows artifact of run 39197233020
# (collected report: 376 misses, C/C++ only); `adv_counts` deliberately holds a
# different number so summing it in cannot pass unnoticed.
SCCACHE_SAMPLE = json.dumps(
    {
        "stats": {
            "compile_requests": 520,
            "compile_requests_executed": 520,
            "cache_hits": {"counts": {"C/C++": 144}, "adv_counts": {"C/C++": 144}},
            "cache_misses": {"counts": {"C/C++": 376}, "adv_counts": {"C/C++": 748}},
            "cache_write_errors": 0,
            "cache_writes": 374,
        },
        "version": "0.17.0",
    }
)


def run_collect(tmp_path: Path, tool: str = "ccache", report_name: str = "cache-stats.json") -> int:
    report = tmp_path / report_name
    return ccs.main(["--tool", tool, "--phase", "build", "--report", str(report)])


def read_report(tmp_path: Path, report_name: str = "cache-stats.json") -> dict:
    return json.loads((tmp_path / report_name).read_text(encoding="utf-8"))


def test_ccache_sample_writes_the_closed_four_field_report(tmp_path, monkeypatch):
    monkeypatch.setattr(
        subprocess, "run",
        lambda *a, **k: subprocess.CompletedProcess(a[0], 0, stdout=CCACHE_SAMPLE, stderr=""),
    )
    assert run_collect(tmp_path) == 0
    assert read_report(tmp_path) == {"phase": "build", "tool": "ccache", "misses": 7, "preprocessed_hits": 477}


def test_ccache_internal_error_is_fatal_and_writes_nothing(tmp_path, monkeypatch):
    monkeypatch.setattr(
        subprocess, "run",
        lambda *a, **k: subprocess.CompletedProcess(a[0], 0, stdout=CCACHE_INTERNAL_ERROR, stderr=""),
    )
    assert run_collect(tmp_path) == 1
    assert not (tmp_path / "cache-stats.json").exists()


@pytest.mark.parametrize("raw", ["", "cache_miss 2", "internal_error\tnot-a-number"])
def test_ccache_unknown_shape_is_fatal(tmp_path, monkeypatch, raw):
    monkeypatch.setattr(
        subprocess, "run",
        lambda *a, **k: subprocess.CompletedProcess(a[0], 0, stdout=raw, stderr=""),
    )
    assert run_collect(tmp_path) == 1
    assert not (tmp_path / "cache-stats.json").exists()


def test_tool_failure_is_fatal(tmp_path, monkeypatch):
    monkeypatch.setattr(
        subprocess, "run",
        lambda *a, **k: subprocess.CompletedProcess(a[0], 2, stdout="", stderr="tool failed"),
    )
    assert run_collect(tmp_path) == 1
    assert not (tmp_path / "cache-stats.json").exists()


def test_sccache_counts_only_the_per_language_counts(tmp_path, monkeypatch):
    monkeypatch.setattr(
        subprocess, "run",
        lambda *a, **k: subprocess.CompletedProcess(a[0], 0, stdout=SCCACHE_SAMPLE, stderr=""),
    )
    assert run_collect(tmp_path, tool="sccache") == 0
    # counts sums to 376; adv_counts keys the same events by compiler kind and is
    # never part of the total (748 here, so summing it in cannot pass unnoticed).
    assert read_report(tmp_path) == {"phase": "build", "tool": "sccache", "misses": 376, "preprocessed_hits": 0}


def test_sccache_write_errors_warn_but_do_not_fail(tmp_path, monkeypatch, capsys):
    payload = json.loads(SCCACHE_SAMPLE)
    payload["stats"]["cache_write_errors"] = 3
    monkeypatch.setattr(
        subprocess, "run",
        lambda *a, **k: subprocess.CompletedProcess(a[0], 0, stdout=json.dumps(payload), stderr=""),
    )
    assert run_collect(tmp_path, tool="sccache") == 0
    assert "3 cache write error" in capsys.readouterr().err
    assert read_report(tmp_path)["misses"] == 376


def test_sccache_missing_or_malformed_miss_counts_are_fatal(tmp_path, monkeypatch):
    payload = json.loads(SCCACHE_SAMPLE)
    del payload["stats"]["cache_misses"]
    monkeypatch.setattr(
        subprocess, "run",
        lambda *a, **k: subprocess.CompletedProcess(a[0], 0, stdout=json.dumps(payload), stderr=""),
    )
    assert run_collect(tmp_path, tool="sccache") == 1

    payload["stats"]["cache_misses"] = {"counts": {"C/C++": "many"}, "adv_counts": {}}
    monkeypatch.setattr(
        subprocess, "run",
        lambda *a, **k: subprocess.CompletedProcess(a[0], 0, stdout=json.dumps(payload), stderr=""),
    )
    assert run_collect(tmp_path, tool="sccache") == 1
    assert not (tmp_path / "cache-stats.json").exists()


def test_existing_report_is_not_overwritten(tmp_path, monkeypatch):
    report = tmp_path / "cache-stats.json"
    report.write_text("sentinel", encoding="utf-8")
    monkeypatch.setattr(
        subprocess, "run",
        lambda *a, **k: subprocess.CompletedProcess(a[0], 0, stdout=CCACHE_SAMPLE, stderr=""),
    )
    assert run_collect(tmp_path) == 1
    assert report.read_text(encoding="utf-8") == "sentinel"


def test_report_lands_in_a_created_directory(tmp_path, monkeypatch):
    monkeypatch.setattr(
        subprocess, "run",
        lambda *a, **k: subprocess.CompletedProcess(a[0], 0, stdout=CCACHE_SAMPLE, stderr=""),
    )
    assert ccs.main(
        ["--tool", "ccache", "--phase", "build",
         "--report", str(tmp_path / "ci-duration" / "cache-stats.json")]
    ) == 0
    assert (tmp_path / "ci-duration" / "cache-stats.json").exists()


@pytest.mark.parametrize("field", ["cache_miss", "preprocessed_cache_hit"])
@pytest.mark.parametrize("value", [None, "-1", "1.5", "True", "many"])
def test_ccache_counts_fail_closed(tmp_path, monkeypatch, field, value):
    lines = [line for line in CCACHE_SAMPLE.splitlines() if not line.startswith(field + "\t")]
    if value is not None:
        lines.append(field + "\t" + value)
    monkeypatch.setattr(ccs, "_run", lambda _: "\n".join(lines))
    assert run_collect(tmp_path) == 1
    assert not (tmp_path / "cache-stats.json").exists()


def test_empty_phase_name_is_rejected(tmp_path):
    with pytest.raises(SystemExit):
        ccs.main(["--tool", "ccache", "--phase", "  ", "--report", str(tmp_path / "r.json")])
