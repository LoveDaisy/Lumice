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
import xml.etree.ElementTree as ET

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


def _write_historical_run(run_dir, selected, shard_assignments, durations, *,
                          incomplete_file=False, incomplete_list=None, failed_reports=None,
                          results_override=None, xml_mutator=None):
    run_dir.mkdir(parents=True, exist_ok=True)
    shards_meta = []
    results = {}
    for index, assigned in enumerate(shard_assignments):
        shard_dir = run_dir / f"shard-{index}"
        shard_dir.mkdir()
        root = ET.Element("testsuites")
        suite = ET.SubElement(root, "testsuite", name="tests")
        assigned_set = set(assigned)
        for name in selected:
            category, case = name.split("/", 1)
            if name in assigned_set:
                attrib = {"classname": category, "name": case, "status": "Success"}
                if name in durations and durations[name] is not None:
                    attrib["time"] = str(durations[name])
                ET.SubElement(suite, "testcase", **attrib)
                results[name] = "Success"
            else:
                ET.SubElement(suite, "testcase", classname=category, name=case, status="Unknown", time="0.000")
        xml_path = shard_dir / "results.xml"
        if xml_mutator is not None:
            xml_mutator(index, xml_path, root)
        else:
            xml_path.write_bytes(ET.tostring(root))
        shards_meta.append({"shard": index, "assigned": list(assigned), "rc": 0, "seconds": 1.0})
    report = {
        "selected": list(selected),
        "results": results if results_override is None else results_override,
        "shards": shards_meta,
        "seconds": 1.0,
        "incomplete": [] if incomplete_list is None else incomplete_list,
        "failed_reports": [] if failed_reports is None else failed_reports,
    }
    (run_dir / "results.json").write_text(json.dumps(report), encoding="utf-8")
    if incomplete_file:
        (run_dir / "incomplete.json").write_text(json.dumps({"reason": "interrupted"}), encoding="utf-8")
    return run_dir


def test_lpt_partition_reduces_skew_and_preserves_contract_and_order():
    # Place heavy cases at indices spaced by 4 so naive count-based assignment
    # piles all heavy cases into shard 0.
    names = []
    durations = {}
    heavy_times = [145.0, 130.0, 115.0, 100.0, 85.0, 75.0, 68.0, 65.0, 60.0, 55.0, 45.0, 31.0]
    for i in range(48):
        if i % 4 == 0:
            name = f"export_parity/heavy_{i // 4}"
            durations[name] = heavy_times[i // 4]
        else:
            name = f"ordinary/case_{i}"
            durations[name] = 0.25 + (i % 5) * 0.2
        names.append(name)
    contract = [
        "harness_contract/warning_leg",
        "harness_contract/watchdog_window",
        "harness_contract/reset_leg",
    ]
    durations[contract[0]] = 3.0
    durations[contract[1]] = 43.0
    durations[contract[2]] = 0.5
    names[11:11] = contract

    # Naive count-balanced baseline (keeping harness_contract grouped).
    naive_shards = [[] for _ in range(4)]
    for name in names:
        if not name.startswith("harness_contract/"):
            min(naive_shards, key=len).append(name)
    min(naive_shards, key=len).extend(contract)
    naive_loads = [sum(durations[n] for n in shard) for shard in naive_shards]
    naive_spread = max(naive_loads) - min(naive_loads)

    shards = RUNNER.partition(names, 4, durations=durations)
    assert shards == RUNNER.partition(names, 4, durations=durations)
    lpt_loads = [sum(durations[n] for n in shard) for shard in shards]
    lpt_spread = max(lpt_loads) - min(lpt_loads)

    assert naive_spread > 500.0
    assert lpt_spread < 25.0
    assert lpt_spread < naive_spread / 20.0

    # Exact union, atomic harness_contract group, and native discovery order.
    assigned = [name for shard in shards for name in shard]
    assert len(assigned) == len(set(assigned)) == len(names)
    assert set(assigned) == set(names)
    owner, = [shard for shard in shards if contract[0] in shard]
    assert [name for name in owner if name in contract] == contract
    order = {name: i for i, name in enumerate(names)}
    for shard in shards:
        assert shard == sorted(shard, key=order.__getitem__)


def test_cold_start_priors_spread_heavy_namespaces_deterministically():
    names = []
    for i in range(32):
        if i % 4 == 0:
            names.append(f"export_parity/case_{i // 4}")
        else:
            names.append(f"ordinary/case_{i}")
    contract = ["harness_contract/first", "harness_contract/second"]
    names[5:5] = contract

    shards = RUNNER.partition(names, 4)
    assert shards == RUNNER.partition(names, 4, durations={})
    ep_counts = [sum(n.startswith("export_parity/") for n in shard) for shard in shards]
    assert ep_counts == [2, 2, 2, 2]
    owner, = [shard for shard in shards if contract[0] in shard]
    assert [n for n in owner if n in contract] == contract
    order = {name: i for i, name in enumerate(names)}
    for shard in shards:
        assert shard == sorted(shard, key=order.__getitem__)


def test_partition_handles_only_contract_cases_and_invalid_duration_values():
    contract = ["harness_contract/a", "harness_contract/b", "harness_contract/c"]
    assert RUNNER.partition(contract, 4) == [contract]

    names = ["export_parity/a", "export_parity/b", "ordinary/c", "ordinary/d"]
    bad_durations = {
        "export_parity/a": float("nan"),
        "export_parity/b": -5.0,
        "ordinary/c": float("inf"),
        "ordinary/d": True,
    }
    shards = RUNNER.partition(names, 2, durations=bad_durations)
    assert [sum(n.startswith("export_parity/") for n in s) for s in shards] == [1, 1]
    assert set().union(*map(set, shards)) == set(names)


@pytest.mark.parametrize("defect", [
    "incomplete_file",
    "incomplete_list",
    "failed_reports",
    "missing_results_json",
    "corrupt_results_json",
    "invalid_utf8_results_json",
    "empty_xml",
    "malformed_xml",
    "unknown_xml_encoding",
    "missing_xml",
    "wrong_root",
    "unfinished_status",
    "contradictory_failure",
    "missing_time",
    "non_numeric_time",
    "negative_time",
    "nan_time",
    "inf_time",
    "missing_case_in_xml",
])
def test_corrupt_or_incomplete_history_safely_falls_back(tmp_path, defect):
    names = [f"ns/case_{i}" for i in range(8)]
    good_durations = {name: float(i + 1) for i, name in enumerate(names)}
    split = [names[:4], names[4:]]

    # Create an older valid run, then a newer defective run.
    older = _write_historical_run(tmp_path / "gui-older", names, split, good_durations)
    newer = tmp_path / "gui-newer"

    def mutate(index, xml_path, root):
        if index != 0:
            xml_path.write_bytes(ET.tostring(root))
            return
        if defect == "empty_xml":
            xml_path.write_text("", encoding="utf-8")
        elif defect == "malformed_xml":
            xml_path.write_text("<testsuites><broken", encoding="utf-8")
        elif defect == "unknown_xml_encoding":
            xml_path.write_bytes(b'<?xml version="1.0" encoding="bogus"?><testsuites/>')
        elif defect == "missing_xml":
            return
        elif defect == "wrong_root":
            xml_path.write_text("<other/>", encoding="utf-8")
        elif defect == "unfinished_status":
            root.find(".//testcase[@status='Success']").set("status", "Running")
            xml_path.write_bytes(ET.tostring(root))
        elif defect == "contradictory_failure":
            case = root.find(".//testcase[@status='Success']")
            ET.SubElement(case, "failure", message="boom")
            xml_path.write_bytes(ET.tostring(root))
        elif defect == "missing_case_in_xml":
            suite = root.find("testsuite")
            suite.remove(suite.find("testcase[@status='Success']"))
            xml_path.write_bytes(ET.tostring(root))
        else:
            xml_path.write_bytes(ET.tostring(root))

    bad_durations = dict(good_durations)
    if defect == "missing_time":
        bad_durations[names[0]] = None
    elif defect == "non_numeric_time":
        bad_durations[names[0]] = "not-a-number"
    elif defect == "negative_time":
        bad_durations[names[0]] = "-1.5"
    elif defect == "nan_time":
        bad_durations[names[0]] = "nan"
    elif defect == "inf_time":
        bad_durations[names[0]] = "inf"

    _write_historical_run(
        newer,
        names,
        split,
        bad_durations,
        incomplete_file=(defect == "incomplete_file"),
        incomplete_list=["shard 0: interrupted"] if defect == "incomplete_list" else None,
        failed_reports=["shard 0: exit=1"] if defect == "failed_reports" else None,
        xml_mutator=mutate,
    )
    if defect == "missing_results_json":
        (newer / "results.json").unlink()
    elif defect == "corrupt_results_json":
        (newer / "results.json").write_text("{not json", encoding="utf-8")
    elif defect == "invalid_utf8_results_json":
        (newer / "results.json").write_bytes(b"\xff\xfe{truncated")

    # Make sure newer has a strictly newer mtime than older.
    now = time.time()
    for target, stamp in ((older, now - 60), (newer, now)):
        os.utime(target, (stamp, stamp))
        rj = target / "results.json"
        if rj.exists():
            os.utime(rj, (stamp, stamp))

    assert RUNNER.read_run_durations(newer) is None
    loaded, sources = RUNNER.load_historical_durations(tmp_path, names=names)
    assert sources == [older.resolve()]
    assert loaded == good_durations

    # Removing the valid older run falls back cleanly to empty durations (cold start).
    for child in sorted(older.rglob("*"), reverse=True):
        child.unlink() if child.is_file() else child.rmdir()
    older.rmdir()
    loaded_cold, sources_cold = RUNNER.load_historical_durations(tmp_path, names=names)
    assert loaded_cold == {}
    assert sources_cold == []


def test_median_history_window_rejects_single_run_outlier_spike(tmp_path):
    names = [f"ns/case_{i}" for i in range(6)]
    split = [names[:3], names[3:]]
    base = {name: float(i + 2) for i, name in enumerate(names)}
    spiked = dict(base)
    spiked[names[0]] = 200.0  # Single noisy run spike

    now = time.time()
    dirs = []
    for idx, durations in enumerate((base, base, spiked)):
        d = _write_historical_run(tmp_path / f"gui-run{idx}", names, split, durations)
        stamp = now - (3 - idx) * 30
        os.utime(d, (stamp, stamp))
        os.utime(d / "results.json", (stamp, stamp))
        dirs.append(d.resolve())

    loaded, sources = RUNNER.load_historical_durations(tmp_path, names=names)
    assert sources == list(reversed(dirs))
    assert loaded[names[0]] == pytest.approx(base[names[0]])
    assert loaded == base


def test_sibling_runs_discovery_only_under_runs_parent_and_prefers_full_overlap(tmp_path):
    names = [f"ns/case_{i}" for i in range(10)]
    full_durations = {name: float(i + 10) for i, name in enumerate(names)}
    tiny_names = names[:2]
    tiny_durations = {name: 99.0 for name in tiny_names}

    runs_root = tmp_path / "runs"
    run_full = runs_root / "20261222T010000Z.aaaaaa"
    run_tiny = runs_root / "20261222T020000Z.bbbbbb"
    run_curr = runs_root / "20261222T030000Z.cccccc"
    run_curr.mkdir(parents=True)
    # Non-directory gui-* sibling artifacts (like test.sh logs) must be ignored.
    (run_full).mkdir(parents=True)
    (run_full / "gui-correctness.attempt-1.log").write_text("log", encoding="utf-8")

    full_gui = _write_historical_run(run_full / "gui-full", names, [names[:5], names[5:]], full_durations)
    tiny_gui = _write_historical_run(run_tiny / "gui-tiny", tiny_names, [tiny_names], tiny_durations)

    now = time.time()
    for target, stamp in ((full_gui, now - 120), (tiny_gui, now - 10)):
        os.utime(target, (stamp, stamp))
        os.utime(target / "results.json", (stamp, stamp))

    # For full suite, skip tiny <50% overlap run and pick the earlier full run.
    loaded, sources = RUNNER.load_historical_durations(run_curr, names=names)
    assert sources == [full_gui.resolve()]
    assert loaded == full_durations

    # For a non-"runs" parent directory, sibling directories are never scanned.
    isolated_parent = tmp_path / "other"
    sibling_a = isolated_parent / "dir_a"
    sibling_b = isolated_parent / "dir_b"
    sibling_b.mkdir(parents=True)
    _write_historical_run(sibling_a / "gui-prev", names, [names[:5], names[5:]], full_durations)
    loaded_iso, sources_iso = RUNNER.load_historical_durations(sibling_b, names=names)
    assert loaded_iso == {}
    assert sources_iso == []


def test_end_to_end_learns_xml_durations_across_sibling_runs_and_accounts_all_cases(tmp_path):
    binary = tmp_path / "timed_gui_fixture"
    binary.write_text(python_script(r'''
import os
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

args = sys.argv[1:]
def value(flag):
    return Path(args[args.index(flag) + 1])

# Put 8 slow cases at indices 0,4,8,... so count-based assignment piles them on shard 0.
names = [f"suite/slow_{i // 4}" if i % 4 == 0 else f"suite/fast_{i}" for i in range(32)]
names[3:3] = ["harness_contract/warning", "harness_contract/reset"]
times = {
    name: (80.0 - 4.0 * int(name.split("_")[-1]) if "slow_" in name
           else (20.0 if name == "harness_contract/warning" else 0.5))
    for name in names
}

if "--list-tests" in args:
    value("--list-tests").write_text("\n".join(names) + "\n", encoding="utf-8")
    sys.exit(0)

selected = value("--run-tests").read_text(encoding="utf-8").splitlines()
selected_set = set(selected)
root = ET.Element("testsuites")
suite = ET.SubElement(root, "testsuite", name="tests")
for name in names:
    category, case = name.split("/", 1)
    if name in selected_set:
        ET.SubElement(suite, "testcase", classname=category, name=case, status="Success",
                      time=f"{times[name]:.3f}")
    else:
        ET.SubElement(suite, "testcase", classname=category, name=case, status="Unknown", time="0.000")
value("--export-junit").write_bytes(ET.tostring(root))
sys.exit(0)
'''))
    binary.chmod(0o755)

    runs_root = tmp_path / "runs"
    run1_root = runs_root / "20261222T010000Z.first"
    run2_root = runs_root / "20261222T020000Z.second"

    res1 = subprocess.run([sys.executable, str(SCRIPT), "--jobs", "4",
                           "--output-root", str(run1_root), str(binary)],
                          capture_output=True, text=True, timeout=20)
    assert res1.returncode == 0, res1.stdout + res1.stderr
    gui1, = [p for p in run1_root.iterdir() if p.is_dir()]
    report1 = json.loads((gui1 / "results.json").read_text(encoding="utf-8"))
    assert report1["scheduling"]["source"] == "cold-start"
    assert report1["scheduling"]["matched"] == 0
    assert len(report1["results"]) == 34

    # Corrupt sibling run newer than run1 must be ignored so run2 still learns from run1.
    broken_root = runs_root / "20261222T013000Z.broken"
    broken_gui = broken_root / "gui-corrupt"
    broken_gui.mkdir(parents=True)
    (broken_gui / "results.json").write_text("{broken", encoding="utf-8")

    res2 = subprocess.run([sys.executable, str(SCRIPT), "--jobs", "4",
                           "--output-root", str(run2_root), str(binary)],
                          capture_output=True, text=True, timeout=20)
    assert res2.returncode == 0, res2.stdout + res2.stderr
    gui2, = [p for p in run2_root.iterdir() if p.is_dir()]
    report2 = json.loads((gui2 / "results.json").read_text(encoding="utf-8"))
    assert report2["scheduling"]["source"] == str(gui1.resolve())
    assert report2["scheduling"]["matched"] == 34
    assert len(report2["results"]) == 34

    # All 8 slow cases should be balanced across the 4 shards (2 per shard),
    # cutting the >500s naive count-balanced skew down to the unavoidable
    # harness_contract atomic-group residual.
    slow_per_shard = [sum("slow_" in n for n in shard["assigned"]) for shard in report2["shards"]]
    assert slow_per_shard == [2, 2, 2, 2]
    est = report2["scheduling"]["estimated_seconds"]
    assert max(est) - min(est) < 20.0

    # Strict union, atomic harness_contract, and discovery order preserved.
    order = {name: i for i, name in enumerate(report2["selected"])}
    assigned = [n for shard in report2["shards"] for n in shard["assigned"]]
    assert len(assigned) == len(set(assigned)) == 34
    contract = ["harness_contract/warning", "harness_contract/reset"]
    owner, = [shard["assigned"] for shard in report2["shards"] if contract[0] in shard["assigned"]]
    assert [n for n in owner if n in contract] == contract
    for shard in report2["shards"]:
        assert shard["assigned"] == sorted(shard["assigned"], key=order.__getitem__)


@pytest.mark.parametrize("corrupt_kind", ["invalid_utf8_json", "unknown_xml_encoding"])
def test_end_to_end_falls_back_to_cold_start_when_only_corrupt_encoding_history_exists(
        native, tmp_path, corrupt_kind):
    output = tmp_path / f"corrupt-only-{corrupt_kind}"
    bad_run = output / "gui-corrupt"
    if corrupt_kind == "invalid_utf8_json":
        bad_run.mkdir(parents=True)
        (bad_run / "results.json").write_bytes(b"\xff\xfe{")
    else:
        names = ["namespace0/case0"]
        _write_historical_run(
            bad_run,
            names,
            [names],
            {"namespace0/case0": 1.0},
            xml_mutator=lambda _i, p, _r: p.write_bytes(b'<?xml version="1.0" encoding="bogus"?><testsuites/>'),
        )

    result = subprocess.run([sys.executable, str(SCRIPT), "--jobs", "4",
                             "--output-root", str(output), str(native)],
                            capture_output=True, text=True, timeout=20)
    assert result.returncode == 0, result.stdout + result.stderr
    current_dirs = [p for p in output.iterdir() if p.is_dir() and p != bad_run]
    assert len(current_dirs) == 1
    report = json.loads((current_dirs[0] / "results.json").read_text(encoding="utf-8"))
    assert report["scheduling"]["source"] == "cold-start"
    assert report["scheduling"]["matched"] == 0
    assert len(report["results"]) == 24
