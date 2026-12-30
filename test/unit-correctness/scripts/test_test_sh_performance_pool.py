"""Exercise test.sh's slow pools with real pytest collection, not a copied splitter.

Native build/ctest, shared-library availability and both load axes are stubbed.
The sandbox python wrapper controls stdlib getloadavg; ps supplies process CPU.
The pytest shim records
argv before removing xdist (not installed in the policy job) and collecting tiny
real cases instead of running simulations. Configured roots bypass --ignore;
the positive control pins that mechanism alongside the fixed entrypoint.
"""
from __future__ import annotations

import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

import pytest

from _script_fixtures import python_script

SCRIPT = Path(__file__).resolve().parents[3] / "scripts" / "test.sh"
ROOTS = ["test/e2e-correctness", "test/performance", "test/extra correctness"]
pytestmark = pytest.mark.skipif(shutil.which("bash") is None, reason="test.sh needs bash")


def _write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def _config(root: Path, roots: list[str]) -> None:
    _write(root / "pyproject.toml", "[tool.pytest.ini_options]\ntestpaths = [\n"
           + "".join(f"    {json.dumps(path)},\n" for path in roots)
           + ']\naddopts = ["-m", "not slow"]\nmarkers = ["slow: slow pool"]\n')


@pytest.fixture
def tree(tmp_path: Path):
    _write(tmp_path / "scripts/test.sh", SCRIPT.read_text(encoding="utf-8"))
    _config(tmp_path, ROOTS)
    for i, root in enumerate(ROOTS):
        _write(tmp_path / root / f"test_case_{i}.py", "import pytest\n"
               "@pytest.mark.slow\ndef test_slow(): pass\n"
               "def test_fast(): pass\n")
    _write(tmp_path / "build/cmake_build/static/CMakeCache.txt", "CMAKE_BUILD_TYPE:STRING=Release\n")
    _write(tmp_path / "test/e2e/capi_runner.py",
           'def lib_candidates(root, build_type): return [root / "liblumice_testapi.so"]\n')
    _write(tmp_path / "test/__init__.py", "")
    _write(tmp_path / "test/e2e/__init__.py", "")
    _write(tmp_path / "liblumice_testapi.so", "")
    bin_dir = tmp_path / "bin"
    _write(bin_dir / "cmake", '#!/bin/sh\nprintf "%s\\n" "$*" >> build-commands\nexit 0\n')
    _write(bin_dir / "ctest", "#!/bin/sh\nprintf 'executed\\n' > sensitive-command-ran\nexit 0\n")
    # The runner's sharding is covered independently; exercise only orchestration here.
    _write(tmp_path / "scripts/gui_parallel.py", '''import subprocess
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
    gui = tmp_path / "build/Release/static/bin/gui_test"
    _write(gui, python_script('''import json
from pathlib import Path
import sys

Path("gui-command").write_text(json.dumps(sys.argv[1:]))
'''))
    gui.chmod(0o755)
    gui_unit = tmp_path / "build/Release/static/bin/gui_unit_test"
    _write(gui_unit, "#!/bin/sh\nprintf 'headless executed\\n' > gui-unit-command\nexit 0\n")
    gui_unit.chmod(0o755)
    composition = tmp_path / "build/Release/static/bin/composition_correctness_test"
    _write(composition, "#!/bin/sh\nprintf 'composition executed\\n' > composition-command\nexit 0\n")
    composition.chmod(0o755)
    _write(tmp_path / "load-mode", "idle")
    _write(bin_dir / "ps", "#!/bin/sh\n"
           'printf "probed\\n" >> ps-probed\n'
           'test "$*" = "-axo pid=,ppid=,pcpu=,comm=" || exit 1\n'
           'if [ "$(cat load-mode)" = busy-cpu ]; then\n'
           "  printf '999999 1 1000000000.0 fixture-busy\\n'\n"
           "else printf '999999 1 0.0 fixture-idle\\n'; fi\n")
    # Pin the interpreter and control the non-command load5 dependency too.
    _write(bin_dir / "python3", python_script('''import os
from pathlib import Path
import sys

if sys.argv[1:2] == ["-"]:
    code = sys.stdin.read()
    def loadavg():
        Path("load-probed").touch()
        return (1e9,) * 3 if Path("load-mode").read_text() == "busy-load" else (0, 0, 0)
    os.getloadavg = loadavg
    sys.argv = sys.argv[1:]
    exec(compile(code, "<sandbox-stdin>", "exec"))
else:
    os.execv(sys.executable, [sys.executable, *sys.argv[1:]])
'''))
    _write(bin_dir / "pytest", python_script('''import json
from pathlib import Path
import subprocess
import sys

args = sys.argv[1:]
log = Path("calls.jsonl")
index = len(log.read_text().splitlines()) if log.exists() else 0
collect_args = []
i = 0
while i < len(args):
    if args[i] == "-n":
        i += 2
    else:
        collect_args.append(args[i])
        i += 1
result = subprocess.run([sys.executable, "-m", "pytest", *collect_args,
                         "--collect-only", "-q"], capture_output=True, text=True)
print(result.stdout, end="")
print(result.stderr, end="", file=sys.stderr)
ids = [line for line in result.stdout.splitlines() if "::" in line]
with log.open("a") as out:
    out.write(json.dumps({"argv": args, "ids": ids, "exit": result.returncode}) + "\\n")
overrides = Path("exit-codes.json")
codes = json.loads(overrides.read_text()) if overrides.exists() else {}
sys.exit(result.returncode or codes.get(str(index), 0))
'''))
    for path in bin_dir.iterdir():
        path.chmod(0o755)
    env = {key: value for key, value in os.environ.items()
           if not key.startswith("PYTEST_")}
    env.update(PATH=str(bin_dir) + os.pathsep + env["PATH"], CI="1",
               LUMICE_WIN_QUICK_LEG="",
               LUMICE_LIB=str(tmp_path / "liblumice_testapi.so"),
               PYTEST_DISABLE_PLUGIN_AUTOLOAD="1")
    return tmp_path, env


def _collect(root: Path, env: dict, *args: str) -> set[str]:
    result = subprocess.run([sys.executable, "-m", "pytest", *args,
                             "-m", "slow", "--collect-only", "-q"],
                            cwd=root, env=env, capture_output=True, text=True, timeout=30)
    assert result.returncode == 0, result.stdout + result.stderr
    return {line for line in result.stdout.splitlines() if "::" in line}


def _run(tree, scope="pr"):
    root, env = tree
    result = subprocess.run(["bash", "scripts/test.sh", scope], cwd=root, env=env,
                            capture_output=True, text=True, timeout=30)
    log = root / "calls.jsonl"
    calls = [json.loads(line) for line in log.read_text().splitlines()] if log.exists() else []
    return result, calls


def test_slow_pools_partition_configured_roots(tree):
    root, env = tree
    baseline = _collect(root, env)
    performance = {node for node in baseline if node.startswith("test/performance/")}
    assert performance, baseline
    ignored = _collect(root, env, "--ignore=test/performance")
    assert ignored == baseline, "positive control must reproduce the configured-root bypass"

    result, calls = _run(tree)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "RESULT: PASS" in result.stdout
    assert len(calls) == 3, calls
    fast, correctness, serial = calls
    assert all(call["exit"] == 0 for call in calls), calls
    first, second = set(correctness["ids"]), set(serial["ids"])
    assert not first & performance, correctness
    assert second == performance
    assert not first & second
    assert first | second == baseline
    assert not set(fast["ids"]) & baseline
    assert len(fast["ids"]) == len(ROOTS)
    assert correctness["argv"] == [ROOTS[0], ROOTS[2], "-n", "3", "-m", "slow"]
    assert serial["argv"] == ["test/performance", "-m", "slow"]
    for name in ("correctness", "performance"):
        assert re.search(rf"slow-e2e/{name}: exit=0 elapsed=\d+s", result.stdout)


@pytest.mark.parametrize("rc1,rc2", [(4, 0), (0, 3), (4, 3)])
def test_slow_pools_do_not_fail_fast_and_keep_error_priority(tree, rc1, rc2):
    root, _ = tree
    _write(root / "exit-codes.json", json.dumps({"1": rc1, "2": rc2}))
    result, calls = _run(tree)
    assert len(calls) == 3, result.stdout + result.stderr
    assert result.returncode == 1  # scope aggregates failures; layer retains the real code
    assert "RESULT: FAIL" in result.stdout
    assert re.search(rf"\[FAIL\] slow-e2e\s+\d+s\s+\(exit={rc1 or rc2}\)", result.stdout)
    assert f"slow-e2e/correctness: exit={rc1}" in result.stdout
    assert f"slow-e2e/performance: exit={rc2}" in result.stdout


@pytest.mark.parametrize("roots", [[], [ROOTS[0]], [*ROOTS, "test/performance"], ["test/performance"]])
def test_invalid_pool_roots_fail_before_any_layer(tree, roots):
    root, _ = tree
    _config(root, roots)
    result, calls = _run(tree)
    assert result.returncode == 2, result.stdout + result.stderr
    assert "testpaths" in result.stderr
    assert not calls
    assert "[RUN]" not in result.stdout


@pytest.mark.parametrize("scope", ["quick", "full"])
def test_non_pr_scopes_do_not_require_performance_root(tree, scope):
    root, _ = tree
    _config(root, [ROOTS[0]])
    result, calls = _run(tree, scope)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "RESULT: PASS" in result.stdout
    assert len(calls) == (0 if scope == "quick" else 1)


@pytest.mark.parametrize("scope", ["quick", "gui"])
@pytest.mark.parametrize("load_axis", ["busy-cpu", "busy-load"])
def test_busy_quick_and_gui_run_without_probing_or_waiting(tree, scope, load_axis):
    root, env = tree
    env.update(CI="", LUMICE_SKIP_GUI_TESTS="")
    _write(root / "load-mode", load_axis)
    result, calls = _run(tree, scope)
    assert result.returncode == 0, result.stdout + result.stderr
    judgments = [line for line in result.stdout.splitlines() if line.startswith("RESULT:")]
    assert judgments == ["RESULT: PASS"], result.stdout
    assert not (root / "sensitive-command-ran").exists()
    assert not calls
    gui_args = json.loads((root / "gui-command").read_text())
    assert gui_args[:2] == ["--fixed-dt", "--filter"]
    assert gui_args[2].startswith("-perf_test,")
    assert gui_args[3:] == ["--no-user-config"]
    run, = (root / "build/quick-gate/runs").iterdir()
    layers = ["build", "install", "gui-unit", "composition", "gui-correctness"] if scope == "quick" else ["gui-correctness"]
    if scope == "quick":
        build = json.loads((run / "build.attempt-1.command.json").read_text())["argv"]
        assert "gui_unit_test" in build
        assert "composition_correctness_test" in build
        assert (root / "composition-command").exists()
        composition = json.loads((run / "composition.attempt-1.command.json").read_text())
        assert composition["argv"] == ["build/Release/static/bin/composition_correctness_test"]
        assert (root / "gui-unit-command").exists()
        unit = json.loads((run / "gui-unit.attempt-1.command.json").read_text())
        assert unit["argv"] == ["build/Release/static/bin/gui_unit_test"]
    if scope == "gui":
        assert not (root / "gui-unit-command").exists()
        assert not (root / "composition-command").exists()
        assert not (root / "build-commands").exists()
        assert not (run / "configure.attempt-1.command.json").exists()
        for layer in ("build", "install"):
            assert not (run / f"{layer}.attempt-1.command.json").exists()
    for layer in ("ctest", "fast-e2e", "win-quick-leg"):
        assert not (run / f"{layer}.attempt-1.command.json").exists()
    gui_metadata = json.loads((run / "gui-correctness.attempt-1.command.json").read_text())
    assert gui_metadata["argv"] == [
        "python3", "scripts/gui_parallel.py", "--output-root", str(run),
        "build/Release/static/bin/gui_test", *gui_args,
    ]
    offsets = []
    for layer in layers:
        metadata = json.loads((run / f"{layer}.attempt-1.command.json").read_text())
        assert metadata["rc"] == 0
        assert (run / f"{layer}.attempt-1.log").exists()
        offsets.append(result.stdout.index(f"[PASS] {layer}"))
    assert offsets == sorted(offsets)
    assert not list(run.glob("*.window.jsonl"))
    assert not (root / "ps-probed").exists()
    assert not (root / "load-probed").exists()
    assert "WINDOW" not in result.stdout
    assert (run / "summary.txt").read_text().endswith("RESULT: PASS\n")


@pytest.mark.parametrize("scope", ["quick", "gui"])
@pytest.mark.parametrize("recovers", [False, True])
def test_quick_and_gui_retry_the_identical_complete_red_layer_once(tree, scope, recovers):
    root, env = tree
    env.update(CI="", LUMICE_SKIP_GUI_TESTS="")
    layer = "gui-correctness"
    stub = root / "build/Release/static/bin/gui_test"
    _write(stub, python_script('''from pathlib import Path
import sys
counter = Path("red-invocations")
count = int(counter.read_text()) + 1 if counter.exists() else 1
counter.write_text(str(count))
print(f"complete-layer invocation={count}", flush=True)
''' + f"sys.exit(0 if {recovers!r} and count == 2 else 9)\n"))
    stub.chmod(0o755)
    result, _ = _run(tree, scope)
    assert result.returncode == (0 if recovers else 1), result.stdout + result.stderr
    assert f"RESULT: {'PASS' if recovers else 'FAIL'}" in result.stdout
    assert "SUSPENDED" not in result.stdout and "WINDOW" not in result.stdout
    assert (root / "red-invocations").read_text() == "2"
    run, = (root / "build/quick-gate/runs").iterdir()
    attempts = [json.loads((run / f"{layer}.attempt-{n}.command.json").read_text()) for n in (1, 2)]
    assert attempts[0]["argv"] == attempts[1]["argv"]
    assert attempts[0]["rc"] == 9 and attempts[1]["rc"] == (0 if recovers else 9)
    for n in (1, 2):
        assert f"complete-layer invocation={n}" in (run / f"{layer}.attempt-{n}.log").read_text()
    assert not list(run.glob("*.attempt-3.*"))
    if recovers:
        assert "[PASS] gui-correctness" in result.stdout


@pytest.mark.parametrize("scope", ["quick", "gui"])
@pytest.mark.parametrize("config", [None, "# missing addopts\n", "invalid [ TOML\n"])
def test_quick_and_gui_do_not_require_pytest_configuration(tree, scope, config):
    root, env = tree
    env.update(CI="", LUMICE_SKIP_GUI_TESTS="")
    if config is None:
        (root / "pyproject.toml").unlink()
    else:
        _write(root / "pyproject.toml", config)
    result, calls = _run(tree, scope)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "RESULT: PASS" in result.stdout
    assert (root / "gui-command").exists()
    assert not calls and not (root / "sensitive-command-ran").exists()


@pytest.mark.parametrize("kind", ["build", "install", "precondition"])
def test_quick_build_and_precondition_red_is_fail_without_retry(tree, kind):
    root, _ = tree
    if kind == "precondition":
        _write(root / "build/cmake_build/static/CMakeCache.txt", "CMAKE_BUILD_TYPE:STRING=\n")
    else:
        _write(root / "bin/cmake", '#!/bin/sh\n'
               f'if [ "$1" = "--{kind}" ]; then exit 9; fi\nexit 0\n')
    result, calls = _run(tree, "quick")
    assert result.returncode == 1, result.stdout + result.stderr
    assert "RESULT: FAIL" in result.stdout
    assert not calls and not (root / "sensitive-command-ran").exists()
    run, = (root / "build/quick-gate/runs").iterdir()
    assert not list(run.glob("*.attempt-2.*"))


@pytest.mark.parametrize("scope", ["quick", "gui"])
@pytest.mark.parametrize("code", [124, 125, 130, 137, 143, None])
def test_quick_and_gui_interruption_or_infra_is_incomplete_not_red_or_pass(tree, scope, code):
    root, env = tree
    env.update(CI="", LUMICE_SKIP_GUI_TESTS="")
    layer = "gui-correctness"
    command = root / "build/Release/static/bin/gui_test"
    _write(command, f"#!/bin/sh\nexit {code}\n" if code is not None
           else "#!/nonexistent-quick-fixture-interpreter\n")
    command.chmod(0o755)
    result, calls = _run(tree, scope)
    assert result.returncode == 2, result.stdout + result.stderr
    assert "RESULT: SUSPENDED" in result.stdout and "rerun required" in result.stdout
    assert "RESULT: FAIL" not in result.stdout and "RESULT: PASS" not in result.stdout
    assert not calls
    run, = (root / "build/quick-gate/runs").iterdir()
    assert not list(run.glob("*.attempt-2.*"))
    assert (run / f"{layer}.attempt-1.log").exists()
    metadata = json.loads((run / f"{layer}.attempt-1.command.json").read_text())
    assert metadata["rc"] == (125 if code is None else code)
    if code is None:
        assert "No such file" in (run / f"{layer}.attempt-1.log").read_text()


@pytest.mark.parametrize("scope", ["quick", "gui"])
@pytest.mark.parametrize("message,suspended", [
    ("[Watchdog] Running time (real clock) for 'fixture' is >60 seconds, aborting.", True),
    ("[Watchdog] Emergency process exit as the test didn't return: 'fixture'.", True),
    ("[Watchdog] Running time for 'fixture' may be excessive.", False),
])
def test_watchdog_kill_is_incomplete_but_warning_does_not_excuse_red(tree, scope, message, suspended):
    root, env = tree
    env.update(CI="", LUMICE_SKIP_GUI_TESTS="")
    layer = "gui-correctness"
    command = root / "build/Release/static/bin/gui_test"
    _write(command, python_script(f"print({message!r})\nraise SystemExit(1)\n"))
    command.chmod(0o755)
    result, _ = _run(tree, scope)
    assert result.returncode == (2 if suspended else 1), result.stdout + result.stderr
    assert f"RESULT: {'SUSPENDED' if suspended else 'FAIL'}" in result.stdout
    run, = (root / "build/quick-gate/runs").iterdir()
    metadata = json.loads((run / f"{layer}.attempt-1.command.json").read_text())
    assert metadata["rc"] == 1
    assert bool(metadata["incomplete"]) == suspended
    assert (run / f"{layer}.attempt-2.log").exists() != suspended


@pytest.mark.parametrize("option", ["--window-budget", "--quiet-seconds", "--probe-interval"])
def test_removed_window_options_are_rejected_explicitly(tree, option):
    root, env = tree
    result = subprocess.run(["bash", "scripts/test.sh", "quick", option, "1"], cwd=root, env=env,
                            capture_output=True, text=True, timeout=15)
    assert result.returncode == 2
    assert f"{option} was removed" in result.stderr
    assert "RESULT:" not in result.stdout
    assert not (root / "build/quick-gate").exists()


def test_testpaths_uses_toml_semantics_not_line_layout(tree):
    root, _ = tree
    config = root / "pyproject.toml"
    config.write_text("[tool.pytest.ini_options]\n"
                      "testpaths = ['test/e2e-correctness', 'test/performance', 'test/extra correctness'] # roots\n"
                      'addopts = ["-m", "not slow"]\nmarkers = ["slow: slow pool"]\n', encoding="utf-8")
    result, calls = _run(tree)
    assert result.returncode == 0, result.stdout + result.stderr
    assert len(calls) == 3
    assert calls[1]["argv"] == [ROOTS[0], ROOTS[2], "-n", "3", "-m", "slow"]


@pytest.mark.parametrize("setting", ["", 'testpaths = "test/performance"\n', 'testpaths = [\n'])
def test_unreadable_testpaths_fails_before_any_layer(tree, setting):
    root, _ = tree
    _write(root / "pyproject.toml", '[tool.pytest.ini_options]\naddopts = ["-m", "not slow"]\n' + setting)
    result, calls = _run(tree)
    assert result.returncode == 2, result.stdout + result.stderr
    assert "could not read pyproject.toml testpaths" in result.stderr
    assert not calls
    assert "[RUN]" not in result.stdout


@pytest.mark.parametrize("recovers", [False, True])
@pytest.mark.parametrize("layer,binary", [("gui-unit", "gui_unit_test"),
                                          ("composition", "composition_correctness_test")])
def test_quick_headless_unit_red_retries_and_controls_later_layers(tree, recovers, layer, binary):
    root, env = tree
    env.update(CI="", LUMICE_SKIP_GUI_TESTS="")
    stub = root / f"build/Release/static/bin/{binary}"
    _write(stub, python_script("""from pathlib import Path
import sys
counter = Path("unit-invocations")
count = int(counter.read_text()) + 1 if counter.exists() else 1
counter.write_text(str(count))
""" + f"sys.exit(0 if {recovers!r} and count == 2 else 9)\n"))
    stub.chmod(0o755)
    result, _ = _run(tree, "quick")
    assert result.returncode == (0 if recovers else 1), result.stdout + result.stderr
    assert (root / "unit-invocations").read_text() == "2"
    assert (root / "gui-command").exists() == recovers
    run, = (root / "build/quick-gate/runs").iterdir()
    attempts = [json.loads((run / f"{layer}.attempt-{n}.command.json").read_text()) for n in (1, 2)]
    assert attempts[0]["argv"] == attempts[1]["argv"]
    assert attempts[0]["rc"] == 9 and attempts[1]["rc"] == (0 if recovers else 9)


@pytest.mark.parametrize("skip_env", ["LUMICE_SKIP_GUI_TESTS", "CI"])
def test_quick_runs_both_headless_layers_when_frame_pool_is_skipped(tree, skip_env):
    root, env = tree
    env.update(CI="", LUMICE_SKIP_GUI_TESTS="")
    env[skip_env] = "1"
    result, _ = _run(tree, "quick")
    assert result.returncode == 0, result.stdout + result.stderr
    assert (root / "gui-unit-command").exists()
    assert (root / "composition-command").exists()
    assert not (root / "gui-command").exists()
    assert "[SKIP] gui-correctness" in result.stdout
    assert "RESULT: PASS" in result.stdout
