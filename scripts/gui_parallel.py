#!/usr/bin/env python3
"""Run the whole native GUI selection in isolated processes and account for every result.

The binary owns discovery/filtering. Ordinary cases are balanced individually;
the clock-contract namespace stays together because it has an intentional predecessor.
Each invocation (including a complete-layer retry) receives a fresh evidence tree.
"""
from __future__ import annotations

import argparse
from contextlib import ExitStack
import json
import math
import os
from pathlib import Path
import signal
import statistics
import subprocess
import sys
import tempfile
import threading
import time
import xml.etree.ElementTree as ET


DEFAULT_CASE_DURATION = 1.0
COLD_START_NAMESPACE_WEIGHTS = {
    "export_parity": 60.0,
    "harness_contract": 10.0,
}
HISTORY_WINDOW = 5
MAX_HISTORY_CANDIDATES = 20


class Incomplete(Exception):
    pass


def save(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def default_duration(name):
    namespace = name.split("/", 1)[0]
    return COLD_START_NAMESPACE_WEIGHTS.get(namespace, DEFAULT_CASE_DURATION)


def estimate_duration(name, durations=None):
    if durations is not None and name in durations:
        value = durations[name]
        if isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value) and value >= 0.0:
            return float(value)
    return default_duration(name)


def partition(names, jobs, durations=None):
    groups = []
    clock_contract = []
    for name in names:
        if name.split("/", 1)[0] == "harness_contract":
            clock_contract.append(name)
        else:
            groups.append([name])
    if clock_contract:
        groups.append(clock_contract)
    if not groups:
        return []
    order = {name: i for i, name in enumerate(names)}
    # Only the clock-contract namespace has intentional inter-case state: its
    # reset leg must follow the warning leg in the same process. Ordinary cases
    # balance individually via LPT (longest processing time first) using
    # historical durations with deterministic cold-start fallbacks.
    weighted = [
        (sum(estimate_duration(name, durations) for name in group), min(order[name] for name in group), group)
        for group in groups
    ]
    weighted.sort(key=lambda item: (-item[0], item[1]))
    shard_count = min(jobs, len(groups))
    shards = [[] for _ in range(shard_count)]
    loads = [0.0] * shard_count
    for weight, _, group in weighted:
        target = min(range(shard_count), key=lambda idx: (loads[idx], len(shards[idx]), idx))
        shards[target].extend(group)
        loads[target] += weight
    return [sorted(shard, key=order.__getitem__) for shard in shards]


def read_names(path):
    names = path.read_text(encoding="utf-8").splitlines()
    if (not names or len(set(names)) != len(names)
            or any("/" not in name or not all(name.split("/", 1)) for name in names)):
        raise ValueError("empty, duplicate or malformed native test manifest")
    return names


def _parse_junit_report(path, expected):
    root = ET.parse(path).getroot()
    if root.tag != "testsuites":
        raise ValueError(f"{path}: expected native testsuites report")
    results = {}
    raw_times = {}
    seen = set()
    for case in root.iter("testcase"):
        identity = f"{case.get('classname', '')}/{case.get('name', '')}"
        if identity in seen:
            raise ValueError(f"{path}: duplicate result {identity}")
        seen.add(identity)
        status = case.get("status")
        if status == "Unknown":  # Native exporter includes unselected registrations.
            continue
        if status not in ("Success", "Error"):
            raise Incomplete(f"{path}: {identity} unfinished status {status!r}")
        if status == "Success" and case.find("failure") is not None:
            raise ValueError(f"{path}: contradictory success/failure {identity}")
        results[identity] = status
        raw_times[identity] = case.get("time")
    if set(results) != set(expected):
        raise Incomplete(f"{path}: selection mismatch: missing={sorted(set(expected) - results.keys())}; "
                         f"unexpected={sorted(results.keys() - set(expected))}")
    return results, raw_times


def read_results(path, expected):
    results, _ = _parse_junit_report(path, expected)
    return results


def read_run_durations(run_dir):
    run_dir = Path(run_dir)
    try:
        if (run_dir / "incomplete.json").exists():
            return None
        report_path = run_dir / "results.json"
        if not report_path.is_file():
            return None
        data = json.loads(report_path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    if not isinstance(data, dict):
        return None
    if data.get("incomplete") or data.get("failed_reports"):
        return None
    selected = data.get("selected")
    results = data.get("results")
    shards = data.get("shards")
    if (not isinstance(selected, list) or not selected
            or not all(isinstance(name, str) for name in selected)
            or len(set(selected)) != len(selected)
            or not isinstance(results, dict)
            or set(results) != set(selected)
            or not isinstance(shards, list) or not shards):
        return None
    durations = {}
    for entry in shards:
        if not isinstance(entry, dict):
            return None
        shard_index = entry.get("shard")
        assigned = entry.get("assigned")
        if (not isinstance(shard_index, int) or isinstance(shard_index, bool)
                or shard_index < 0
                or not isinstance(assigned, list) or not assigned
                or not all(isinstance(name, str) for name in assigned)):
            return None
        xml_path = run_dir / f"shard-{shard_index}" / "results.xml"
        try:
            _, raw_times = _parse_junit_report(xml_path, assigned)
        except (OSError, ET.ParseError, LookupError, ValueError, Incomplete):
            return None
        for identity, raw_time in raw_times.items():
            if identity in durations or raw_time is None:
                return None
            try:
                seconds = float(raw_time)
            except (TypeError, ValueError):
                return None
            if not math.isfinite(seconds) or seconds < 0.0:
                return None
            durations[identity] = seconds
    if set(durations) != set(selected):
        return None
    return durations


def _candidate_run_dirs(output_root, current_dir=None):
    root = Path(output_root).resolve()
    current = Path(current_dir).resolve() if current_dir is not None else None
    search_roots = [root]
    parent = root.parent
    if parent != root and parent.name == "runs":
        try:
            for sibling in parent.iterdir():
                try:
                    if sibling.is_symlink() or not sibling.is_dir():
                        continue
                    if sibling.resolve() == root:
                        continue
                    search_roots.append(sibling)
                except OSError:
                    continue
        except OSError:
            pass
    candidates = []
    for base in search_roots:
        try:
            entries = list(base.iterdir())
        except OSError:
            continue
        for entry in entries:
            if not entry.name.startswith("gui-"):
                continue
            try:
                if entry.is_symlink() or not entry.is_dir():
                    continue
                resolved = entry.resolve()
                if current is not None and resolved == current:
                    continue
                if (resolved / "incomplete.json").exists():
                    continue
                report = resolved / "results.json"
                if not report.is_file():
                    continue
                mtime_ns = max(resolved.stat().st_mtime_ns, report.stat().st_mtime_ns)
            except OSError:
                continue
            candidates.append((mtime_ns, str(resolved), resolved))
    candidates.sort(key=lambda item: (item[0], item[1]), reverse=True)
    return [item[2] for item in candidates]


def _aggregate_durations(samples):
    by_case = {}
    for durations in samples:
        for name, seconds in durations.items():
            by_case.setdefault(name, []).append(seconds)
    return {name: float(statistics.median(values)) for name, values in by_case.items()}


def load_historical_durations(output_root, names=None, current_dir=None, window=HISTORY_WINDOW):
    expected = set(names) if names is not None else None
    if expected is not None and not expected:
        return {}, []
    matched_runs = []
    partial_runs = []
    for candidate in _candidate_run_dirs(output_root, current_dir=current_dir)[:MAX_HISTORY_CANDIDATES]:
        durations = read_run_durations(candidate)
        if not durations:
            continue
        if expected is None:
            matched_runs.append((durations, candidate))
            if len(matched_runs) >= window:
                break
            continue
        overlap = len(expected.intersection(durations))
        if overlap == 0:
            continue
        if overlap * 2 >= len(expected):
            matched_runs.append((durations, candidate))
            if len(matched_runs) >= window:
                break
        elif len(partial_runs) < window:
            partial_runs.append((durations, candidate))
    chosen = matched_runs if matched_runs else partial_runs
    if not chosen:
        return {}, []
    return _aggregate_durations([durations for durations, _ in chosen]), [path for _, path in chosen]


class Children:
    def __init__(self):
        self.cancelled = False
        self.active = []

    def cancel(self, _signum, _frame):
        self.cancelled = True

    def start(self, argv, directory, output):
        if self.cancelled:
            raise Incomplete("cancelled before spawn")
        env = dict(os.environ)
        temp = directory / "tmp"
        temp.mkdir()
        env.update(TMPDIR=str(temp), TMP=str(temp), TEMP=str(temp))
        options = ({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP}
                   if os.name == "nt" else {"start_new_session": True})
        child = subprocess.Popen(argv, cwd=directory, env=env, stdout=output,
                                 stderr=subprocess.STDOUT, **options)
        self.active.append(child)  # Signal handler only sets a flag across Popen publication.
        child.gui_started = time.monotonic()

        def observe_exit():
            child.wait()
            child.gui_seconds = time.monotonic() - child.gui_started

        child.gui_observer = threading.Thread(target=observe_exit, daemon=True)
        child.gui_observer.start()
        return child

    def wait(self, child):
        while not self.cancelled:
            try:
                return child.wait(timeout=0.1)
            except subprocess.TimeoutExpired:
                pass
        raise Incomplete("cancelled during execution")

    def close(self):
        # Kill every owned tree, including a descendant left behind by an exited leader.
        for child in self.active:
            if os.name == "nt":
                if child.poll() is None:
                    subprocess.run(["taskkill.exe", "/PID", str(child.pid), "/T", "/F"],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=5)
            else:
                try:
                    os.killpg(child.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
        for child in self.active:
            child.wait()


def interrupted(rc, log):
    normalized = 128 - rc if rc < 0 else rc
    if normalized in (124, 125, 130, 137, 143):
        return True
    return any("[Watchdog]" in line and ("aborting." in line or "Emergency process exit" in line)
               for line in log.read_text(encoding="utf-8", errors="replace").splitlines())


def execute(args, native_args, directory, children):
    start = time.monotonic()
    binary = str(Path(args.binary).resolve())
    # Output and selection options belong to this coordinator, never a shared caller path.
    reserved = {"--export-dir", "--export-junit", "--list-tests", "--run-tests"}
    if reserved.intersection(native_args):
        raise ValueError("output/manifest options are owned by gui_parallel.py")
    discovery = directory / "discovery"
    discovery.mkdir()
    manifest = directory / "selected.txt"
    command = [binary, *native_args, "--list-tests", str(manifest)]
    with (discovery / "output.log").open("wb") as output:
        child = children.start(command, discovery, output)
        rc = children.wait(child)
    save(discovery / "command.json", {"argv": command, "rc": rc})
    if rc:
        if interrupted(rc, discovery / "output.log"):
            raise Incomplete(f"native discovery interrupted exit={rc}; see {discovery}")
        print(f"GUI discovery failed exit={rc}; see {discovery}", flush=True)
        return 1
    names = read_names(manifest)
    durations, history_sources = load_historical_durations(args.output_root, names=names, current_dir=directory)
    shards = partition(names, args.jobs, durations=durations)
    estimated_loads = [sum(estimate_duration(name, durations) for name in shard) for shard in shards]
    matched = sum(name in durations for name in names)
    source_label = str(history_sources[0]) if history_sources else "cold-start"
    source_detail = (f"{source_label} (median of {len(history_sources)} runs)"
                     if len(history_sources) > 1 else source_label)
    est_summary = ", ".join(f"s{i}={load:.1f}s" for i, load in enumerate(estimated_loads))
    print(f"GUI schedule: source={source_detail}, matched={matched}/{len(names)}, estimated=[{est_summary}]",
          flush=True)
    results = {}
    metadata = []
    with ExitStack() as stack:
        workers = []
        for index, assigned in enumerate(shards):
            shard = directory / f"shard-{index}"
            shard.mkdir()
            exports = shard / "exports"
            exports.mkdir()
            assignment = shard / "selected.txt"
            assignment.write_text("".join(name + "\n" for name in assigned), encoding="utf-8")
            argv = [binary, *native_args, "--run-tests", str(assignment),
                    "--export-dir", str(exports), "--export-junit", str(shard / "results.xml")]
            output = stack.enter_context((shard / "output.log").open("wb"))
            child = children.start(argv, shard, output)
            workers.append((child, shard, assigned, argv))
        incomplete = []
        failed_reports = []
        red = False
        for index, (child, shard, assigned, argv) in enumerate(workers):
            rc = children.wait(child)
            child.gui_observer.join()
            seconds = child.gui_seconds
            entry = {"shard": index, "argv": argv, "pid": child.pid, "rc": rc,
                     "seconds": seconds, "estimated_seconds": round(estimated_loads[index], 3),
                     "assigned": assigned}
            metadata.append(entry)
            save(shard / "command.json", entry)
            print(f"GUI shard {index}: exit={rc}, cases={len(assigned)}, observed={seconds:.2f}s; {shard}", flush=True)
            is_interrupted = interrupted(rc, shard / "output.log")
            if is_interrupted:
                incomplete.append(f"shard {index}: interrupted exit={rc}")
            try:
                actual = read_results(shard / "results.xml", assigned)
                results.update(actual)
                red = red or rc != 0 or "Error" in actual.values()
            except (OSError, ET.ParseError, ValueError, Incomplete) as error:
                if rc != 0 and not is_interrupted:
                    # Preserve quick's ordinary red/crash verdict even when the
                    # failing process did not export XML. Only explicit infra,
                    # cancellation and watchdog evidence bypasses its retry.
                    red = True
                    failed_reports.append(f"shard {index}: exit={rc}; {error}")
                else:
                    incomplete.append(str(error))
        scheduling = {
            "source": source_label,
            "sources": [str(path) for path in history_sources],
            "matched": matched,
            "total": len(names),
            "estimated_seconds": [round(load, 3) for load in estimated_loads],
        }
        save(directory / "results.json", {"selected": names, "results": results, "shards": metadata,
                                           "scheduling": scheduling,
                                           "seconds": time.monotonic() - start,
                                           "incomplete": incomplete, "failed_reports": failed_reports})
        if incomplete:
            raise Incomplete("; ".join(incomplete))
    passed = sum(value == "Success" for value in results.values())
    print(f"GUI union: {passed}/{len(names)} passed; {len(shards)} shards; evidence={directory}", flush=True)
    return 1 if red else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--output-root", type=Path, default=Path(tempfile.gettempdir()) / "lumice-gui-runs")
    parser.add_argument("binary")
    args, native_args = parser.parse_known_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    args.output_root.mkdir(parents=True, exist_ok=True)
    directory = Path(tempfile.mkdtemp(prefix="gui-", dir=args.output_root)).resolve()
    print(f"GUI evidence: {directory}", flush=True)
    children = Children()
    old = {sig: signal.signal(sig, children.cancel) for sig in (signal.SIGINT, signal.SIGTERM)}
    try:
        return execute(args, native_args, directory, children)
    except (Incomplete, OSError, ET.ParseError) as error:
        save(directory / "incomplete.json", {"reason": str(error)})
        print(f"GUI incomplete: {error}", flush=True)
        return 125
    except ValueError as error:
        print(f"GUI invalid selection: {error}", flush=True)
        return 1
    finally:
        children.close()
        for sig, handler in old.items():
            signal.signal(sig, handler)


if __name__ == "__main__":
    sys.exit(main())
