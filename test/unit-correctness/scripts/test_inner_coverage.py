"""The inner loop removes only registered executions contained in a parent."""
from __future__ import annotations

import json
import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path
from unittest.mock import patch

import pytest

from _script_fixtures import python_script

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "scripts"))
import test_inner  # noqa: E402


def plan(*files: str) -> dict:
    result, _ = test_inner.derive(list(files), "main", False)
    return result


@pytest.mark.parametrize("path,face,layers", [
    (".github/workflows/release.yml", "github", ""),
    (".github/dependabot.yml", "github", ""),
    ("README.md", "docs", ""),
    ("doc/figure.svg", "docs", ""),
    (".github/README.md", "docs", ""),
    ("src/gui/main.cpp", "gui", "ctest gui-correctness"),
    ("src/analytic/band_sum.hpp", "analytic", "unit-gtest"),
    ("src/core/quadrature.hpp", "core", "ctest"),
    ("src/main.cpp", "shell", "fast-e2e ctest-unit-correctness"),
    ("src/launcher/probe.c", "shell", "fast-e2e ctest-unit-correctness"),
    ("CMakeLists.txt", "build-system", "ctest"),
    ("cmake/export_surfaces.cmake", "build-system", "ctest"),
    ("scripts/test_inner.py", "scripts", ""),
    ("site/pages/home.html", "site", "script-unit-pytest"),
    ("test/gui/test_gui_main.cpp", "test:test/gui/**", "ctest gui-correctness"),
    ("test/unit-correctness/gui/test_config_summary_rows.cpp", "test:test/unit-correctness/gui/**", "ctest"),
    ("test/unit-correctness/scripts/test_inner_coverage.py", "test:test/unit-correctness/scripts/**", "script-unit-pytest"),
    ("test/composition-correctness/gui/test_document_roundtrip_chain.cpp", "test:test/composition-correctness/gui/**", "composition-gui"),
    ("test/parity-cross-backend/backend/test_metal.py", "test:test/parity-cross-backend/**", "parity"),
    ("test/golden-analytic/case.json", "test:test/golden-analytic/**", "golden-analytic"),
    ("test/e2e-correctness/test_cli.py", "test:test/e2e-correctness/**", "fast-e2e"),
    ("test/regression-sentinel/test_ms_filter_leak.py", "test:test/regression-sentinel/**", "fast-e2e"),
    ("test/e2e/base.py", "test:test/e2e/**", "fast-e2e"),
    ("test/fixtures/v3_config.json", "test:test/fixtures/**", "ctest fast-e2e"),
    ("test/support/env_var.hpp", "test:test/support/**", "ctest fast-e2e"),
    ("test/performance/test_throughput.py", "test:test/performance/**", ""),
    ("test/unit-correctness/analytic/test_band_sum.cpp", "test-unit-tu", "unit-gtest"),
    ("test/unit-correctness/data.json", "test-misc", "ctest fast-e2e"),
    ("test/CMakeLists.txt", "test-misc", "ctest fast-e2e"),
    ("src/core/shared/optics_shared.h", "core", "ctest parity"),
])
def test_face_table_preserves_selection(path: str, face: str, layers: str) -> None:
    mapping = {"src/analytic/band_sum.hpp": "analytic", "src/core/quadrature.hpp": "foundation",
               "src/core/shared/optics_shared.h": "foundation"}
    with patch.object(test_inner, "load_layer_map", return_value=mapping):
        result, rows = test_inner.derive([path], "main", False)
    assert rows[0][2] == face
    assert result["requested_layers"] == layers.split() + ["checkers", "format"]
    executed = "ctest" if layers == "ctest parity" else layers
    assert result["layers"] == executed.split() + ["checkers", "format"]
    assert result["build_needed"] == (layers not in ("", "script-unit-pytest"))


def test_unknown_path_still_refuses() -> None:
    with pytest.raises(test_inner.DerivationError, match="pyproject.toml maps to no face"):
        plan("pyproject.toml")


def test_analytic_source_selects_analytic_unit_suites(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(test_inner, "REPO", tmp_path)
    monkeypatch.setattr(test_inner, "load_layer_map", lambda: {"src/analytic/kernel.hpp": "analytic"})
    analytic = tmp_path / test_inner.UNIT_TU_PREFIX / "analytic"
    analytic.mkdir(parents=True)
    (analytic / "test_plain.cpp").write_text("TEST(AnalyticPlain, Case) {}\n")
    (analytic / "test_param.cpp").write_text(
        "TEST_P(AnalyticParam, Case) {}\nINSTANTIATE_TEST_SUITE_P(Samples, AnalyticParam, Values(1));\n"
    )
    result, rows = test_inner.derive(["src/analytic/kernel.hpp"], "main", False)
    assert rows == [("src/analytic/kernel.hpp", "layer:analytic", "analytic")]
    assert result["layers"] == ["unit-gtest", "checkers", "format"]
    assert result["gtest_filter"] == "AnalyticPlain.*:AnalyticParam.*:*/AnalyticParam.*"
    assert result["gtest_suites"] == {"plain": ["AnalyticPlain"], "param": {"AnalyticParam": ["Samples"]}}


def test_mixed_faces_keep_original_selection_but_execute_parent_once() -> None:
    result = plan(
        "test/fixtures/v3_config.json",
        "test/composition-correctness/gui/test_document_roundtrip_chain.cpp",
        "test/unit-correctness/analytic/test_band_sum.cpp",
    )
    assert {"ctest", "composition-gui", "unit-gtest", "fast-e2e"} <= set(result["requested_layers"])
    assert "ctest" in result["layers"]
    assert "composition-gui" not in result["layers"]
    assert "unit-gtest" not in result["layers"]
    assert result["gtest_filter"]
    assert result["covered"]["unit-gtest"].startswith("ctest ")


def test_unit_label_contains_direct_unit_but_does_not_remove_e2e() -> None:
    result = plan("src/main.cpp", "test/unit-correctness/analytic/test_band_sum.cpp")
    assert "ctest-unit-correctness" in result["layers"]
    assert "unit-gtest" in result["requested_layers"]
    assert "unit-gtest" not in result["layers"]
    assert "fast-e2e" in result["layers"]


def test_removed_unit_execution_keeps_its_per_suite_guard(monkeypatch: pytest.MonkeyPatch) -> None:
    result = plan("src/main.cpp", "test/unit-correctness/analytic/test_band_sum.cpp")
    repo = test_inner.REPO
    working = repo / test_inner.BUILD_TREE / "test"
    unit = {
        "name": "LumiceUnitCorrectnessTest",
        "command": [
            sys.executable, str(repo / "scripts/gtest_parallel.py"), "unit",
            str(repo / "build/Release/static/bin/unit_correctness_test"),
            str(repo / "test/fixtures/v3_config.json"), str(working), str(repo),
        ],
        "properties": [
            {"name": "LABELS", "value": ["unit-correctness", "gtest-duration"]},
            {"name": "WORKING_DIRECTORY", "value": str(working)},
        ],
    }

    def ctest(argv: list[str], **_kwargs: object):
        selected = [unit] if "-L" in argv or argv[-1] == "^LumiceUnitCorrectnessTest$" else []
        return type("Result", (), {"returncode": 0, "stderr": "", "stdout": json.dumps({"tests": selected})})()

    monkeypatch.setattr(test_inner.subprocess, "run", ctest)
    monkeypatch.setattr(test_inner, "reconcile", lambda *_args: ["ReviewUnregisteredSuite"])
    with pytest.raises(RuntimeError, match="declared suites absent.*ReviewUnregisteredSuite"):
        test_inner.validate_coverage(result)
    monkeypatch.setattr(test_inner, "reconcile", lambda *_args: [])
    test_inner.validate_coverage(result)


def test_gtest_environment_filter_prevents_unit_containment() -> None:
    with patch.dict(test_inner.os.environ, {"GTEST_FILTER": "OtherSuite.*"}):
        result = plan("src/main.cpp", "test/unit-correctness/analytic/test_band_sum.cpp")
    assert "unit-gtest" in result["layers"]
    assert "unit-gtest" not in result["covered"]


def test_report_environment_prevents_direct_unit_containment() -> None:
    with patch.dict(test_inner.os.environ, {"GTEST_OUTPUT": "xml:/tmp/report/"}):
        result = plan("src/main.cpp", "test/unit-correctness/analytic/test_band_sum.cpp")
    assert "unit-gtest" in result["layers"]
    assert "ctest-unit-correctness" in result["layers"]


def test_kernel_parity_is_not_repeated_after_full_ctest() -> None:
    with patch.object(test_inner, "load_layer_map", return_value={"src/core/shared/kernel.hpp": "sim"}):
        result = plan("src/core/shared/kernel.hpp")
    assert "parity" in result["requested_layers"]
    assert "parity" not in result["layers"]


@pytest.mark.skipif(os.name == "nt", reason="POSIX SIGTERM and PID liveness probe")
def test_cancel_during_suite_reconciliation_reaps_listing_child(tmp_path: Path) -> None:
    working_dir = tmp_path / "build/cmake_build/static/test"
    working_dir.mkdir(parents=True)
    marker = tmp_path / "listing.pid"
    binary = tmp_path / "slow_gtest"
    binary.write_text(python_script(
        "import os, time\n"
        "from pathlib import Path\n"
        f"Path({str(marker)!r}).write_text(str(os.getpid()))\n"
        "time.sleep(30)\n"
    ))
    binary.chmod(0o755)
    script = (
        "import sys; from pathlib import Path; "
        f"sys.path.insert(0, {str(Path(test_inner.__file__).parent)!r}); "
        "import test_inner; "
        f"test_inner.REPO = Path({str(tmp_path)!r}); "
        f"test_inner.selected_suite_headers(Path({str(binary)!r}), 'Sample.*')"
    )
    outer = subprocess.Popen([sys.executable, "-c", script], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    child_pid = None
    try:
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline and not marker.exists() and outer.poll() is None:
            time.sleep(0.01)
        assert marker.exists(), outer.communicate(timeout=2)
        child_pid = int(marker.read_text())
        outer.send_signal(signal.SIGTERM)
        _, stderr = outer.communicate(timeout=8)
        assert outer.returncode != 0, stderr
        with pytest.raises(ProcessLookupError):
            os.kill(child_pid, 0)
    finally:
        if outer.poll() is None:
            outer.kill()
            outer.wait()
        if child_pid is not None:
            try:
                os.kill(child_pid, signal.SIGKILL)
            except ProcessLookupError:
                pass


@pytest.mark.skipif(os.name == "nt", reason="POSIX shebang stand-in executable")
@pytest.mark.parametrize("listing_fails", [False, True])
def test_direct_preflight_failure_clears_old_xml_and_cannot_publish_listing(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, listing_fails: bool,
) -> None:
    monkeypatch.setattr(test_inner, "REPO", tmp_path)
    build_dir = tmp_path / test_inner.BUILD_TREE
    (build_dir / "test").mkdir(parents=True)
    (build_dir / "CMakeCache.txt").write_text("CMAKE_BUILD_TYPE:STRING=Release\n")
    binary = tmp_path / "build/Release/static/bin/unit_correctness_test"
    binary.parent.mkdir(parents=True)
    report = tmp_path / "previous.xml"
    binary.write_text(python_script(
        "import os, sys\n"
        "from pathlib import Path\n"
        "if 'GTEST_OUTPUT' in os.environ:\n"
        "    Path(os.environ['GTEST_OUTPUT'][4:]).write_text('<listing-only/>')\n"
        f"print('Known.\\n  Case')\n"
        f"sys.exit({7 if listing_fails else 0})\n"
    ))
    binary.chmod(0o755)
    plan_file = tmp_path / "plan.json"
    plan_file.write_text(json.dumps({
        "gtest_filter": "Missing.*", "gtest_suites": {"plain": ["Missing"], "param": {}},
    }))
    report.write_text("<old-green/>")
    with patch.dict(os.environ, {"GTEST_OUTPUT": f"xml:{report}"}):
        if listing_fails:
            with pytest.raises(RuntimeError, match="--gtest_list_tests failed"):
                test_inner.cmd_gtest(type("Args", (), {"plan_file": str(plan_file), "target": "unit"})())
        else:
            assert test_inner.cmd_gtest(type("Args", (), {"plan_file": str(plan_file), "target": "unit"})()) == 1
    assert not report.exists()


@pytest.mark.skipif(os.name == "nt", reason="POSIX SIGTERM and PID liveness probe")
def test_direct_preflight_cancel_removes_old_xml_and_reaps_listing(tmp_path: Path) -> None:
    build_dir = tmp_path / test_inner.BUILD_TREE
    (build_dir / "test").mkdir(parents=True)
    (build_dir / "CMakeCache.txt").write_text("CMAKE_BUILD_TYPE:STRING=Release\n")
    binary = tmp_path / "build/Release/static/bin/unit_correctness_test"
    binary.parent.mkdir(parents=True)
    marker = tmp_path / "child.pid"
    report = tmp_path / "previous.xml"
    report.write_text("<old-green/>")
    binary.write_text(python_script(
        "import os, time\n"
        "from pathlib import Path\n"
        f"Path({str(marker)!r}).write_text(str(os.getpid()))\n"
        "if 'GTEST_OUTPUT' in os.environ:\n"
        "    Path(os.environ['GTEST_OUTPUT'][4:]).write_text('<listing-only/>')\n"
        "time.sleep(30)\n"
    ))
    binary.chmod(0o755)
    plan_file = tmp_path / "plan.json"
    plan_file.write_text(json.dumps({
        "gtest_filter": "Sample.*", "gtest_suites": {"plain": ["Sample"], "param": {}},
    }))
    script = (
        "import sys; from pathlib import Path; "
        f"sys.path.insert(0, {str(Path(test_inner.__file__).parent)!r}); "
        "import test_inner; "
        f"test_inner.REPO = Path({str(tmp_path)!r}); "
        f"test_inner.cmd_gtest(type('Args', (), {{'plan_file': {str(plan_file)!r}, 'target': 'unit'}})())"
    )
    outer = subprocess.Popen(
        [sys.executable, "-c", script], env=dict(os.environ, GTEST_OUTPUT=f"xml:{report}"),
        stdout=subprocess.PIPE, stderr=subprocess.PIPE,
    )
    child_pid = None
    try:
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline and not marker.exists() and outer.poll() is None:
            time.sleep(0.01)
        assert marker.exists(), outer.communicate(timeout=2)
        child_pid = int(marker.read_text())
        outer.send_signal(signal.SIGTERM)
        _, stderr = outer.communicate(timeout=8)
        assert outer.returncode != 0, stderr
        assert not report.exists()
        with pytest.raises(ProcessLookupError):
            os.kill(child_pid, 0)
    finally:
        if outer.poll() is None:
            outer.kill()
            outer.wait()
        if child_pid is not None:
            try:
                os.kill(child_pid, signal.SIGKILL)
            except ProcessLookupError:
                pass


def test_runtime_containment_checks_the_original_unanchored_selector(monkeypatch: pytest.MonkeyPatch) -> None:
    with patch.object(test_inner, "load_layer_map", return_value={"src/core/shared/kernel.hpp": "sim"}):
        result = plan("src/core/shared/kernel.hpp")
    registered = [
        {"name": "LumiceParityTest", "command": ["bin"], "properties": []},
        {"name": "ExtraLumiceParityTest", "command": ["other"], "properties": []},
    ]

    def ctest(argv: list[str], **_kwargs: object):
        if "-R" in argv:
            selected = [test for test in registered if re.search(argv[-1], test["name"])]
        else:
            selected = registered[:1]  # the second registration has no parity label
        return type("Result", (), {"returncode": 0, "stderr": "", "stdout": json.dumps({"tests": selected})})()

    monkeypatch.setattr(test_inner.subprocess, "run", ctest)
    with pytest.raises(RuntimeError, match="parity: CTest registration no longer contained"):
        test_inner.validate_coverage(result)


def test_registration_change_refuses_containment(monkeypatch: pytest.MonkeyPatch) -> None:
    result = plan("test/fixtures/v3_config.json", "test/composition-correctness/gui/test_document_roundtrip_chain.cpp")

    class Result:
        returncode = 0
        stderr = ""
        stdout = json.dumps({"tests": []})

    monkeypatch.setattr(test_inner.subprocess, "run", lambda *args, **kwargs: Result())
    with pytest.raises(RuntimeError, match="no longer contained"):
        test_inner.validate_coverage(result)
