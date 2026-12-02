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
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import threading
import time
import xml.etree.ElementTree as ET


class Incomplete(Exception):
    pass


def save(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def partition(names, jobs):
    groups = []
    clock_contract = []
    for name in names:
        if name.split("/", 1)[0] == "harness_contract":
            clock_contract.append(name)
        else:
            groups.append([name])
    if clock_contract:
        groups.append(clock_contract)
    shards = [[] for _ in range(min(jobs, len(groups)))]
    # Only the clock-contract namespace has intentional inter-case state: its
    # reset leg must follow the warning leg in the same process. Ordinary cases
    # balance individually; a namespace can contain most of the suite's work.
    for group in groups:
        min(shards, key=len).extend(group)
    order = {name: i for i, name in enumerate(names)}
    return [sorted(shard, key=order.__getitem__) for shard in shards]


def read_names(path):
    names = path.read_text(encoding="utf-8").splitlines()
    if (not names or len(set(names)) != len(names)
            or any("/" not in name or not all(name.split("/", 1)) for name in names)):
        raise ValueError("empty, duplicate or malformed native test manifest")
    return names


def read_results(path, expected):
    root = ET.parse(path).getroot()
    if root.tag != "testsuites":
        raise ValueError(f"{path}: expected native testsuites report")
    results = {}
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
    if set(results) != set(expected):
        raise Incomplete(f"{path}: selection mismatch: missing={sorted(set(expected) - results.keys())}; "
                         f"unexpected={sorted(results.keys() - set(expected))}")
    return results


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
    shards = partition(names, args.jobs)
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
                     "seconds": seconds, "assigned": assigned}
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
        save(directory / "results.json", {"selected": names, "results": results, "shards": metadata,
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
