"""The real quick orchestrator owns status aggregation and parallelism.

Use a file rendezvous rather than elapsed-time thresholds: the local build stub
cannot finish until the Windows child has observed it running, and vice versa.
No SSH or simulator is used by these orchestration tests.
"""
from __future__ import annotations

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

import pytest

SCRIPT = Path(__file__).resolve().parents[3] / "scripts/test.sh"
pytestmark = pytest.mark.skipif(shutil.which("bash") is None, reason="test.sh needs bash")


def _write(root, name, content):
    path = root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding="utf-8")
    path.chmod(0o755)


@pytest.fixture
def tree(tmp_path):
    _write(tmp_path, "scripts/test.sh", SCRIPT.read_text())
    _write(tmp_path, "build/cmake_build/static/CMakeCache.txt", "CMAKE_BUILD_TYPE:STRING=Release\n")
    _write(tmp_path, "pyproject.toml", 'addopts = ["-m", "not slow"]\n')
    _write(tmp_path, "build/Release/static/bin/gui_unit_test", "#!/bin/sh\nexit 0\n")
    _write(tmp_path, "build/Release/static/bin/composition_correctness_test", "#!/bin/sh\nexit 0\n")
    _write(tmp_path, "bin/cmake", "#!/bin/sh\nexit 0\n")
    _write(tmp_path, "bin/ctest", "#!/bin/sh\nexit 0\n")
    _write(tmp_path, "bin/pytest", "#!/bin/sh\nexit 0\n")
    _write(tmp_path, "bin/python3", f'#!/bin/sh\nexec "{sys.executable}" "$@"\n')
    _write(tmp_path, "scripts/gui_parallel.py", '''import subprocess
import sys

args = sys.argv[1:]
if args[:1] == ["--output-root"]:
    args = args[2:]
try:
    raise SystemExit(subprocess.call(args))
except OSError as error:
    print(error, file=sys.stderr)
    raise SystemExit(125)
''')
    # Keep GUI out of this contract without CI=1 (which explicitly disables win).
    env = dict(os.environ, PATH=str(tmp_path / "bin") + os.pathsep + os.environ["PATH"],
               CI="", LUMICE_SKIP_GUI_TESTS="1", LUMICE_WIN_QUICK_LEG="1")
    return tmp_path, env


def _run(tree, marker="PASS", code=0, scope="quick"):
    root, env = tree
    _write(root, "scripts/win_quick_leg.sh",
           f"#!/bin/sh\nprintf '%s\\n' \"$*\" >> win-invocations\n"
           f"printf 'WIN_LEG_RESULT: %s\\n' '{marker}'\nexit {code}\n")
    result = subprocess.run(["bash", "scripts/test.sh", scope], cwd=root, env=env,
                            text=True, capture_output=True, timeout=15)
    summaries = [line for line in result.stdout.splitlines() if line.startswith("RESULT:")]
    assert len(summaries) == 1, result.stdout + result.stderr
    return result, summaries[0]


@pytest.mark.parametrize("marker,code,summary,exit_code", [
    ("PASS", 0, "PASS", 0),
    ("FAIL stage=build reason=command-failed", 1, "SUSPENDED FAIL stage=build reason=command-failed", 2),
    ("FAIL stage=ctest reason=no-tests", 1, "SUSPENDED FAIL stage=ctest reason=no-tests", 2),
    ("FAIL stage=sync reason=tree-mismatch", 1, "SUSPENDED FAIL stage=sync reason=tree-mismatch", 2),
    ("SKIPPED unreachable", 0, "SUSPENDED SKIPPED unreachable", 2),
    ("SKIPPED busy", 0, "SUSPENDED SKIPPED busy", 2),
    ("SKIPPED lfs-dirty resources/lumice.ico", 0, "SUSPENDED SKIPPED lfs-dirty", 2),
    ("PASS", 7, "SUSPENDED PASS; exit=7", 2),
    ("SKIPPED busy", 7, "SUSPENDED SKIPPED busy; exit=7", 2),
    ("garbage", 0, "SUSPENDED garbage", 2),
    ("PASSgarbage", 0, "SUSPENDED PASSgarbage", 2),
])
def test_status_and_exit_mapping(tree, marker, code, summary, exit_code):
    result, line = _run(tree, marker, code)
    assert result.returncode == exit_code, result.stdout + result.stderr
    assert f"(win: {summary}" in line
    assert line.startswith("RESULT: SUSPENDED" if exit_code else "RESULT: PASS")
    root, _ = tree
    invocations = (root / "win-invocations").read_text().splitlines()
    assert len(invocations) == (2 if exit_code else 1)
    assert len(set(invocations)) == 1
    run, = (root / "build/quick-gate/runs").iterdir()
    if exit_code:
        attempts = [json.loads((run / f"win-quick-leg.attempt-{n}.command.json").read_text())
                    for n in (1, 2)]
        assert attempts[0]["argv"] == attempts[1]["argv"]
        assert not list(run.glob("*.window.jsonl"))
    assert "[PASS] build" in result.stdout
    assert "[PASS] install" in result.stdout
    assert "[PASS] fast-e2e" not in result.stdout
    assert not (run / "ctest.attempt-1.command.json").exists()
    assert not (run / "fast-e2e.attempt-1.command.json").exists()


@pytest.mark.parametrize("content", ["exit 9", "printf 'WIN_LEG_RESULT: PASS\\nWIN_LEG_RESULT: PASS\\n'"])
def test_missing_or_duplicate_marker_is_red(tree, content):
    root, env = tree
    _write(root, "scripts/win_quick_leg.sh", content + "\n")
    result = subprocess.run(["bash", "scripts/test.sh", "quick"], cwd=root, env=env,
                            text=True, capture_output=True, timeout=15)
    assert result.returncode == 2, result.stdout + result.stderr
    assert result.stdout.count("RESULT: SUSPENDED") == 1
    assert "original logs retained; retrying once" in result.stdout
    assert "WINDOW" not in result.stdout
    run, = (root / "build/quick-gate/runs").iterdir()
    assert (run / "win-quick-leg.attempt-2.command.json").exists()


@pytest.mark.parametrize("setting,ci", [("", ""), ("1", "1")])
def test_disabled_leg_keeps_result_shape(tree, setting, ci):
    root, env = tree
    env.update(LUMICE_WIN_QUICK_LEG=setting, CI=ci)
    result, line = _run(tree, "FAIL stage=build reason=must-not-run", 1)
    assert result.returncode == 0
    assert line == "RESULT: PASS"
    assert "[SKIP] win-quick-leg" in result.stdout
    assert "not-enabled" in result.stdout
    assert not (root / "build/win_quick_leg.last.log").exists()


@pytest.mark.parametrize("scope", ["full", "gui"])
def test_non_quick_scopes_do_not_start_windows_leg(tree, scope):
    result, line = _run(tree, "FAIL stage=build reason=must-not-run", 1, scope=scope)
    assert result.returncode == 0
    assert line == "RESULT: PASS"
    assert "win-quick-leg" not in result.stdout


def test_leg_is_parallel_with_local_build_and_keeps_ctest_labels(tree):
    root, env = tree
    # Each child records its entry, then waits on the other. Sequential execution
    # cannot satisfy the handshake and is killed by subprocess.run's bound.
    _write(root, "bin/cmake", """#!/bin/sh
if [ "$1" = --build ]; then
    printf '%s\\n' "$*" > local-entered
    while [ ! -f win-entered ]; do sleep 0.05; done
fi
""")
    _write(root, "scripts/win_quick_leg.sh", """#!/bin/sh
printf '%s\\n' "$1" > win-entered
while [ ! -f local-entered ]; do sleep 0.05; done
printf 'WIN_LEG_RESULT: PASS\\n'
""")
    result = subprocess.run(["bash", "scripts/test.sh", "quick"], cwd=root, env=env,
                            text=True, capture_output=True, timeout=15)
    assert result.returncode == 0, result.stdout + result.stderr
    labels = (root / "win-entered").read_text().strip()
    assert labels == "unit-correctness|composition-correctness|parity|golden-analytic"
    assert (root / "local-entered").read_text().startswith("--build ")
    assert "(win: PASS)" in result.stdout


@pytest.mark.parametrize("mutation,expected", [
    ("untracked-asset", "FAIL stage=sync reason=transfer"),
    ("tracked-asset", "SKIPPED lfs-dirty"),
    ("symlink", "FAIL stage=sync reason=package-exception"),
    ("gitlink", "FAIL stage=sync reason=package-exception"),
])
def test_real_packager_checks_head_entries_not_untracked_assets(tmp_path, mutation, expected):
    root = SCRIPT.parents[1]
    _write(tmp_path, "scripts/win_quick_leg.sh", (root / "scripts/win_quick_leg.sh").read_text())
    for name in ("win_quick_leg_remote.cmd", "win_quick_leg_remote.ps1"):
        _write(tmp_path, "scripts/" + name, (root / "scripts" / name).read_text())
    _write(tmp_path, "resources/asset.txt", "tracked asset\n")

    def git(*args):
        return subprocess.check_output(["git", *args], cwd=tmp_path, text=True).strip()

    git("init", "-q")
    git("config", "user.email", "test@example.invalid")
    git("config", "user.name", "Packager Test")
    git("add", ".")
    git("commit", "-qm", "fixture")
    if mutation == "symlink":
        try:
            (tmp_path / "linked-asset").symlink_to("resources/asset.txt")
        except OSError:
            pytest.skip("OS does not permit symlink creation")
        git("add", "linked-asset")
        git("commit", "-qm", "symlink fixture")
    elif mutation == "gitlink":
        git("update-index", "--add", "--cacheinfo", "160000," + git("rev-parse", "HEAD") + ",submodule")
        git("commit", "-qm", "gitlink fixture")
    elif mutation == "tracked-asset":
        (tmp_path / "resources/asset.txt").write_text("dirty tracked asset\n")
    else:
        (tmp_path / "resources/untracked.txt").write_text("not part of HEAD\n")
    # Exercise the actual HEAD packager, stopping at transfer without a network.
    _write(tmp_path, "bin/ssh", "#!/bin/sh\ncase \"$*\" in *' type '*) exit 1 ;; esac\nexit 0\n")
    _write(tmp_path, "bin/scp", "#!/bin/sh\nexit 27\n")
    env = dict(os.environ, PATH=str(tmp_path / "bin") + os.pathsep + os.environ["PATH"],
               LUMICE_WIN_QUICK_HOST="fixture", LUMICE_WIN_QUICK_WS="C:/fixture/ws-winleg")
    result = subprocess.run(["bash", "scripts/win_quick_leg.sh"], cwd=tmp_path, env=env,
                            text=True, capture_output=True, timeout=30)
    assert f"WIN_LEG_RESULT: {expected}" in result.stdout, result.stdout + result.stderr
    assert result.returncode == (0 if mutation == "tracked-asset" else 1)
