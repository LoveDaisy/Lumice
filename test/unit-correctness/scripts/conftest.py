"""Differential oracle: run main's checker for every existing zero-hit phase fixture."""
import copy
import json
from pathlib import Path
import subprocess
import sys
import types

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "scripts"))


@pytest.fixture(scope="session")
def main_checker(tmp_path_factory):
    root = Path(__file__).resolve().parents[3]
    base = "200a0430b25f1d1a2c13430a11eeb8d5bd282857"  # Frozen pre-v5 main, not the moving branch.
    source = subprocess.run(["git", "show", f"{base}:scripts/check_test_durations.py"], cwd=root,
                            text=True, capture_output=True)
    if source.returncode:
        return None  # Shallow CI lacks history; ordinary assertions still run.
    source = source.stdout
    path = tmp_path_factory.mktemp("main-checker") / "check_test_durations.py"
    path.write_text(source, encoding="utf-8")
    module = types.ModuleType("main_checker")
    module.__file__ = str(path)
    exec(compile(source, str(path), "exec"), module.__dict__)
    return module


@pytest.fixture(autouse=True)
def compare_zero_hit_fixtures(monkeypatch, main_checker):
    import check_test_durations as checker
    original = checker.check_phases

    def compare(*args, **kwargs):
        result = original(*args, **kwargs)
        reports = kwargs.get("cache_reports") or {}
        if main_checker is not None and not any(report.get("preprocessed_hits", 0) for report in reports.values()):
            expected = main_checker.check_phases(*copy.deepcopy(args), **copy.deepcopy(kwargs))
            assert json.dumps(result).encode() == json.dumps(expected).encode()
        return result

    monkeypatch.setattr(checker, "check_phases", compare)
