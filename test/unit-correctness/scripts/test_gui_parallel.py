"""Native-manifest and JUnit contract probes for the GUI process coordinator."""
from __future__ import annotations

import importlib.util
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import time

import pytest

from _script_fixtures import python_script

SCRIPT = Path(__file__).resolve().parents[3] / "scripts/gui_parallel.py"
SPEC = importlib.util.spec_from_file_location("gui_parallel", SCRIPT)
RUNNER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(RUNNER)


@pytest.mark.parametrize("direct", [False, True])
def test_python_fixture_preserves_spaced_interpreter_and_arguments(tmp_path, monkeypatch, direct):
    interpreter = tmp_path / "python space's $literal" / "python"
    interpreter.parent.mkdir()
    interpreter.symlink_to(sys.executable)
    binary = tmp_path / "fixture space's $literal"
    with monkeypatch.context() as patch:
        patch.setattr(sys, "executable", str(interpreter))
        binary.write_text(python_script("import json, sys\nprint(json.dumps(sys.argv[1:]))\n"))
    binary.chmod(0o755)
    arguments = ["argument with spaces", "quote's $literal"]
    command = [str(binary)] if direct else [sys.executable, str(binary)]
    result = subprocess.run([*command, *arguments], capture_output=True, text=True, timeout=10)
    assert result.returncode == 0, result.stderr
    assert json.loads(result.stdout) == arguments


@pytest.fixture
def native(tmp_path):
    binary = tmp_path / "gui fixture"
    binary.write_text(python_script(r'''
import os
from pathlib import Path
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
args = sys.argv[1:]
def value(flag):
    return Path(args[args.index(flag) + 1])
names = [f"namespace{i}/case{j}" for i in range(8) for j in range(3)]
mode = os.environ.get("GUI_FIXTURE_MODE", "")
if "--list-tests" in args:
    if mode == "discovery-red":
        sys.exit(9)
    if mode == "discovery-interruption":
        sys.exit(130)
    value("--list-tests").write_text("\n".join(names) + "\n")
    sys.exit(0)
selected = value("--run-tests").read_text().splitlines()
if mode == "ordinary-crash":
    import signal
    os.kill(os.getpid(), signal.SIGUSR1)
if mode == "red-without-report":
    sys.exit(9)
if mode == "cancel":
    child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)"])
    Path("pids.json").write_text(__import__("json").dumps([os.getpid(), child.pid]))
    child.wait()
    sys.exit(0)
for key in ("TMPDIR", "TMP", "TEMP"):
    assert Path(os.environ[key]).is_relative_to(Path.cwd())
assert value("--export-dir").is_relative_to(Path.cwd())
if mode == "watchdog":
    print("[Watchdog] Emergency process exit as the test didn't return", flush=True)
    sys.exit(1)
root = ET.Element("testsuites")
for name in names:
    category, case = name.split("/")
    if mode == "missing" and name == selected[0]:
        continue
    status = "Unknown" if name not in selected else "Success"
    if mode == "failure" and name in selected and name == "namespace3/case1":
        status = "Error"
    if mode == "running" and name == selected[0]:
        status = "Running"
    ET.SubElement(root, "testcase", classname=category, name=case, status=status)
if mode == "duplicate":
    root.append(root[0])
if mode == "extra":
    ET.SubElement(root, "testcase", classname="unknown", name="case", status="Success")
value("--export-junit").write_bytes(ET.tostring(root))
if mode == "malformed":
    value("--export-junit").write_text("<broken")
sys.exit(1 if mode == "failure" and "namespace3/case1" in selected else 0)
'''))
    binary.chmod(0o755)
    return binary


def invoke(native, tmp_path, jobs=4, mode=""):
    output = tmp_path / f"runs-{jobs}-{mode}"
    env = dict(os.environ, GUI_FIXTURE_MODE=mode)
    result = subprocess.run([sys.executable, str(SCRIPT), "--jobs", str(jobs),
                             "--output-root", str(output), str(native),
                             "--fixed-dt", "--filter", "-perf_test", "--no-user-config"],
                            env=env, capture_output=True, text=True, timeout=20)
    directory, = output.iterdir()
    return result, directory


def test_parallel_union_equals_single_process_and_preserves_registration_order(native, tmp_path):
    serial, first = invoke(native, tmp_path, jobs=1)
    parallel, second = invoke(native, tmp_path)
    assert serial.returncode == parallel.returncode == 0, serial.stdout + parallel.stdout
    baseline = json.loads((first / "results.json").read_text())
    merged = json.loads((second / "results.json").read_text())
    assert baseline["results"] == merged["results"]
    assert len(merged["results"]) == 24
    assert len(merged["shards"]) == 4
    assigned = [name for shard in merged["shards"] for name in shard["assigned"]]
    assert len(assigned) == len(set(assigned)) == len(merged["selected"])
    order = {name: index for index, name in enumerate(merged["selected"])}
    for shard in merged["shards"]:
        assert shard["assigned"] == sorted(shard["assigned"], key=order.__getitem__)
    assert max(len(shard["assigned"]) for shard in merged["shards"]) == 6
    assert all(shard["seconds"] >= 0 for shard in merged["shards"])


def test_clock_contract_predecessor_pair_stays_in_one_process():
    names = [f"ordinary/case{i}" for i in range(20)]
    contract = ["harness_contract/warning", "harness_contract/reset"]
    names[9:9] = contract
    shards = RUNNER.partition(names, 4)
    owner, = [shard for shard in shards if contract[0] in shard]
    assert [name for name in owner if name in contract] == contract
    assert set().union(*map(set, shards)) == set(names)


def test_negative_control_is_attributed_and_makes_union_red(native, tmp_path):
    result, directory = invoke(native, tmp_path, mode="failure")
    assert result.returncode == 1, result.stdout + result.stderr
    report = json.loads((directory / "results.json").read_text())
    assert report["results"]["namespace3/case1"] == "Error"
    owner, = [shard for shard in report["shards"] if "namespace3/case1" in shard["assigned"]]
    assert owner["rc"] == 1
    assert sum(shard["rc"] != 0 for shard in report["shards"]) == 1
    assert not report["incomplete"]


@pytest.mark.parametrize("mode,expected", [("discovery-red", 1), ("discovery-interruption", 125)])
def test_discovery_preserves_red_versus_interruption(native, tmp_path, mode, expected):
    result, directory = invoke(native, tmp_path, mode=mode)
    assert result.returncode == expected, result.stdout + result.stderr
    assert (directory / "incomplete.json").exists() == (expected == 125)
    assert not list(directory.glob("shard-*"))


@pytest.mark.parametrize("mode", ["ordinary-crash", "red-without-report"])
def test_ordinary_worker_red_keeps_retry_verdict_even_without_xml(native, tmp_path, mode):
    if mode == "ordinary-crash" and os.name == "nt":
        pytest.skip("POSIX signal verdict")
    result, directory = invoke(native, tmp_path, mode=mode)
    assert result.returncode == 1, result.stdout + result.stderr
    report = json.loads((directory / "results.json").read_text())
    assert len(report["failed_reports"]) == 4
    assert not report["incomplete"]
    assert not (directory / "incomplete.json").exists()


@pytest.mark.parametrize("mode", ["missing", "running", "extra", "malformed", "watchdog"])
def test_incomplete_execution_never_publishes_green(native, tmp_path, mode):
    result, directory = invoke(native, tmp_path, mode=mode)
    assert result.returncode == 125, result.stdout + result.stderr
    assert (directory / "incomplete.json").exists()
    assert "GUI union:" not in result.stdout


def test_duplicate_result_is_not_a_completed_union(native, tmp_path):
    result, directory = invoke(native, tmp_path, mode="duplicate")
    assert result.returncode == 125, result.stdout + result.stderr
    assert "duplicate" in (directory / "incomplete.json").read_text()


@pytest.mark.skipif(os.name == "nt", reason="POSIX owned process-group assertion")
def test_cancellation_stops_owned_worker_trees(native, tmp_path):
    output = tmp_path / "cancel"
    log = tmp_path / "cancel.log"
    with log.open("wb") as stream:
        proc = subprocess.Popen([sys.executable, str(SCRIPT), "--output-root", str(output), str(native)],
                                env=dict(os.environ, GUI_FIXTURE_MODE="cancel"), stdout=stream, stderr=stream)
        try:
            deadline = time.monotonic() + 10
            while len(list(output.glob("gui-*/shard-*/pids.json"))) < 4:
                assert time.monotonic() < deadline, log.read_text()
                time.sleep(0.02)
            pids = [json.loads(path.read_text())[0] for path in output.glob("gui-*/shard-*/pids.json")]
            proc.send_signal(signal.SIGTERM)
            assert proc.wait(timeout=10) == 125
            for pid in pids:
                with pytest.raises(ProcessLookupError):
                    os.kill(pid, 0)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()


def test_discovery_rejects_empty_and_duplicate_manifests(tmp_path):
    path = tmp_path / "manifest"
    for text in ("", "a/b\na/b\n", "bad\n"):
        path.write_text(text)
        with pytest.raises(ValueError):
            RUNNER.read_names(path)
