#!/usr/bin/env python3
"""Observe CI timing targets; block only runaway tests or invalid evidence.

Registry v6 keeps measured test baselines and phase targets. Tests above 1.5x
baseline and phases above target warn; only tests above 4x baseline, 180s,
or 30s without registration fail timing policy. Failed commands and invalid
or missing reports remain errors, never successful timing observations.
"""
from __future__ import annotations

import argparse
import json
import math
from dataclasses import dataclass, field
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_REGISTRY = REPO_ROOT / "test" / "duration_registry.json"

THRESHOLD_S = 30.0
SLOWDOWN_FACTOR = 1.5
HARD_SLOWDOWN_FACTOR = 4.0
HARD_CEILING_S = 180.0
ROUND_TO_S = 5

REGISTRY_VERSION = 6
ENTRY_FIELDS = ("id", "job", "ci_seconds", "reason")
PHASE_FIELDS = ("job", "phase", "max_seconds", "reason")
PER_MISS_FIELDS = ("overhead_seconds", "max_seconds_per_miss", "max_seconds_per_preprocessed_hit")
CACHE_TOOLS = ("ccache", "sccache")
PLACEHOLDER_REASON = "TODO"
class RegistryError(Exception):
    pass


def _positive_number(value, where: str) -> float:
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise RegistryError(f"{where} must be a positive number")
    number = float(value)
    if not math.isfinite(number) or number <= 0:
        raise RegistryError(f"{where} must be a positive finite number")
    return number


def _non_negative_number(value, where: str) -> float:
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise RegistryError(f"{where} must be a non-negative number")
    number = float(value)
    if not math.isfinite(number) or number < 0:
        raise RegistryError(f"{where} must be a non-negative finite number")
    return number


def _reason(value: str, where: str) -> None:
    if not value.strip() or value.strip() == PLACEHOLDER_REASON:
        raise RegistryError(f"{where}: reason must explain the retained workload")


def load_registry(path: Path) -> tuple[list[dict], list[dict]]:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise RegistryError(f"{path}: cannot read: {error}") from error
    expected_top = {"version", "entries", "phase_budgets"}
    if not isinstance(data, dict) or set(data) != expected_top:
        raise RegistryError(f"{path}: top level must have exactly {', '.join(sorted(expected_top))}")
    if data["version"] != REGISTRY_VERSION:
        raise RegistryError(f"{path}: version {data['version']!r} is not {REGISTRY_VERSION}")

    entries = data["entries"]
    if not isinstance(entries, list):
        raise RegistryError(f"{path}: 'entries' must be a list")
    seen_entries = set()
    for index, entry in enumerate(entries):
        where = f"{path}: entries[{index}]"
        if not isinstance(entry, dict) or set(entry) != set(ENTRY_FIELDS):
            raise RegistryError(f"{where}: must have exactly the fields {', '.join(ENTRY_FIELDS)}")
        for field in ("id", "job", "reason"):
            if not isinstance(entry[field], str):
                raise RegistryError(f"{where}: '{field}' must be a string")
        _reason(entry["reason"], where)
        _positive_number(entry["ci_seconds"], f"{where}: 'ci_seconds'")
        if not entry["id"] or not entry["job"]:
            raise RegistryError(f"{where}: 'id' and 'job' must be non-empty")
        key = (entry["id"], entry["job"])
        if key in seen_entries:
            raise RegistryError(f"{where}: duplicate entry for {entry['id']} in job {entry['job']!r}")
        seen_entries.add(key)

    budgets = data["phase_budgets"]
    if not isinstance(budgets, list):
        raise RegistryError(f"{path}: 'phase_budgets' must be a list")
    seen_budgets = set()
    for index, budget in enumerate(budgets):
        where = f"{path}: phase_budgets[{index}]"
        fields = set(budget) if isinstance(budget, dict) else set()
        allowed = (
            set(PHASE_FIELDS),
            set(PHASE_FIELDS) | {"members"},
            set(PHASE_FIELDS) | {"per_miss"},
        )
        if fields not in allowed:
            raise RegistryError(
                f"{where}: must have the phase fields and at most one of 'members' or 'per_miss'"
            )
        for field in ("job", "phase", "reason"):
            if not isinstance(budget[field], str) or (field != "reason" and not budget[field]):
                raise RegistryError(f"{where}: '{field}' must be a non-empty string")
        _reason(budget["reason"], where)
        _positive_number(budget["max_seconds"], f"{where}: 'max_seconds'")
        per_miss = budget.get("per_miss")
        if per_miss is not None:
            # The allowed field sets above already exclude members+per_miss, so
            # a budget here carries per_miss on a single phase, never an
            # aggregate.
            if not isinstance(per_miss, dict) or set(per_miss) != set(PER_MISS_FIELDS):
                raise RegistryError(f"{where}: 'per_miss' must have exactly the fields {', '.join(PER_MISS_FIELDS)}")
            _non_negative_number(per_miss["overhead_seconds"], f"{where}: 'per_miss.overhead_seconds'")
            _positive_number(per_miss["max_seconds_per_miss"], f"{where}: 'per_miss.max_seconds_per_miss'")
            _non_negative_number(per_miss["max_seconds_per_preprocessed_hit"],
                                 f"{where}: 'per_miss.max_seconds_per_preprocessed_hit'")
        members = budget.get("members", [budget["phase"]])
        if not isinstance(members, list) or not members or any(not isinstance(v, str) or not v for v in members):
            raise RegistryError(f"{where}: 'members' must be a non-empty list of non-empty strings")
        if len(set(members)) != len(members):
            raise RegistryError(f"{where}: 'members' contains duplicates")
        key = (budget["job"], budget["phase"])
        if key in seen_budgets:
            raise RegistryError(f"{where}: duplicate phase budget {budget['phase']} in job {budget['job']!r}")
        seen_budgets.add(key)
    return entries, budgets


def load_reports(paths: list[Path]) -> dict[str, float]:
    merged: dict[str, float] = {}
    for path in paths:
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as error:
            raise ValueError(f"{path}: cannot read duration report: {error}") from error
        if not isinstance(data, dict):
            raise ValueError(f"{path}: a duration report must be a JSON object")
        for key, value in data.items():
            try:
                seconds = float(value)
            except (TypeError, ValueError) as error:
                raise ValueError(f"{path}: {key!r} has invalid duration {value!r}") from error
            if not isinstance(key, str) or not key or not math.isfinite(seconds) or seconds < 0:
                raise ValueError(f"{path}: duration ids must be non-empty and values finite and non-negative")
            merged[key] = max(merged.get(key, 0.0), seconds)
    return merged


def load_phase_reports(paths: list[Path]) -> dict[str, float]:
    phases: dict[str, float] = {}
    for path in paths:
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as error:
            raise ValueError(f"{path}: cannot read phase report: {error}") from error
        if not isinstance(data, dict) or set(data) != {"phase", "seconds", "exit_code"}:
            raise ValueError(f"{path}: phase report must contain exactly phase, seconds and exit_code")
        phase = data["phase"]
        seconds = data["seconds"]
        exit_code = data["exit_code"]
        if not isinstance(phase, str) or not phase:
            raise ValueError(f"{path}: phase must be a non-empty string")
        if isinstance(seconds, bool) or not isinstance(seconds, (int, float)) or not math.isfinite(seconds) or seconds < 0:
            raise ValueError(f"{path}: seconds must be finite and non-negative")
        if isinstance(exit_code, bool) or not isinstance(exit_code, int):
            raise ValueError(f"{path}: exit_code must be an integer")
        if exit_code != 0:
            raise ValueError(f"{path}: phase {phase!r} exited with code {exit_code}")
        if phase in phases:
            raise ValueError(f"{path}: duplicate phase report for {phase}")
        phases[phase] = float(seconds)
    return phases


def load_cache_reports(paths: list[Path]) -> dict[str, dict]:
    reports: dict[str, dict] = {}
    for path in paths:
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as error:
            raise ValueError(f"{path}: cannot read cache report: {error}") from error
        if not isinstance(data, dict) or set(data) != {"phase", "tool", "misses", "preprocessed_hits"}:
            raise ValueError(f"{path}: cache report must contain exactly phase, tool, misses and preprocessed_hits")
        phase, tool, misses = data["phase"], data["tool"], data["misses"]
        if not isinstance(phase, str) or not phase:
            raise ValueError(f"{path}: phase must be a non-empty string")
        if tool not in CACHE_TOOLS:
            raise ValueError(f"{path}: tool must be one of {', '.join(CACHE_TOOLS)}")
        for field in ("misses", "preprocessed_hits"):
            if isinstance(data[field], bool) or not isinstance(data[field], int) or data[field] < 0:
                raise ValueError(f"{path}: {field} must be a non-negative integer")
        if phase in reports:
            raise ValueError(f"{path}: duplicate cache report for {phase}")
        reports[phase] = {"tool": tool, "misses": misses, "preprocessed_hits": data["preprocessed_hits"]}
    return reports


def round_up(seconds: float) -> int:
    return max(ROUND_TO_S, int(math.ceil(seconds / ROUND_TO_S)) * ROUND_TO_S)


def skeleton(test_id: str, job: str, seconds: float) -> str:
    return json.dumps({"id": test_id, "job": job, "ci_seconds": round_up(seconds), "reason": PLACEHOLDER_REASON})


@dataclass
class Assessment:
    errors: list[str] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)
    rows: list[tuple[str, str, float, float, str]] = field(default_factory=list)


def check(job: str, durations: dict[str, float], entries: list[dict]) -> Assessment:
    result = Assessment()
    registered = {entry["id"]: entry for entry in entries if entry["job"] == job}
    missing = sorted(set(registered) - durations.keys())
    if missing:
        result.warnings.append(f"registered ids absent from job {job!r}: {', '.join(missing)}; update the registry")
    for test_id, seconds in sorted(durations.items(), key=lambda item: (-item[1], item[0])):
        entry = registered.get(test_id)
        baseline = entry["ci_seconds"] if entry else None
        target = SLOWDOWN_FACTOR * baseline if baseline is not None else THRESHOLD_S
        hard_limit = min(HARD_SLOWDOWN_FACTOR * baseline, HARD_CEILING_S) if baseline else THRESHOLD_S
        if seconds > hard_limit:
            limits = f"4x registered {baseline:g}s or {HARD_CEILING_S:g}s absolute ceiling" if entry else (
                f"{THRESHOLD_S:g}s unregistered-test ceiling; register justified work: {skeleton(test_id, job, seconds)}"
            )
            result.errors.append(f"{test_id} took {seconds:.1f}s in job {job!r}, exceeding {limits}")
            status = "FAIL"
        elif seconds > target:
            result.warnings.append(
                f"{test_id} took {seconds:.1f}s in job {job!r}, over 1.5x registered {baseline:g}s baseline"
            )
            status = "WARN"
        else:
            continue  # Healthy individual tests do not flood the timing table.
        result.rows.append(("test", test_id, seconds, target, status))
    return result


def check_phases(
    job: str,
    phases: dict[str, float],
    budgets: list[dict],
    cache_reports: dict[str, dict] | None = None,
    skip_phases: set[str] | None = None,
) -> Assessment:
    result = Assessment()
    skipped = skip_phases or set()
    selected = [budget for budget in budgets if budget["job"] == job]
    known_members = {member for budget in selected for member in budget.get("members", [budget["phase"]])}
    for phase in sorted(set(phases) - known_members):
        result.errors.append(f"phase {phase!r} for job {job!r} has no registered phase target")
    for budget in selected:
        name = budget["phase"]
        members = budget.get("members", [name])
        if skipped and (name in skipped or set(members) & skipped):
            continue
        missing = sorted(set(members) - phases.keys())
        if missing:
            result.errors.append(f"phase {name!r} for job {job!r} is missing reports for: {', '.join(missing)}")
            continue
        seconds = sum(phases[member] for member in members)
        target = budget["max_seconds"]
        detail = ""
        if per_miss := budget.get("per_miss"):
            report = (cache_reports or {}).get(name)
            if report is None:
                result.errors.append(f"phase {name!r}: missing --cache-report; measurement fails closed")
                continue
            misses, hits = report["misses"], report["preprocessed_hits"]
            adaptive = (per_miss["overhead_seconds"] + per_miss["max_seconds_per_miss"] * misses
                        + per_miss["max_seconds_per_preprocessed_hit"] * hits)
            target = min(target, adaptive)
            detail = f" ({misses} misses, {hits} preprocessed hits; adaptive target {adaptive:g}s)"
        status = "WARN" if seconds > target else "OK"
        if status == "WARN":
            result.warnings.append(
                f"phase {name!r} for job {job!r} took {seconds:.1f}s, over target {target:g}s{detail}"
            )
        result.rows.append(("phase", name, seconds, target, status))
    return result


def timing_table(rows: list[tuple[str, str, float, float, str]]) -> list[str]:
    lines = ["| Kind | Test / phase | Seconds | Target (s) | Status |", "|---|---|---:|---:|---|"]
    for kind, name, seconds, target, status in rows:
        name = name.replace("|", "&#124;").replace("\n", " ")
        lines.append(f"| {kind} | {name} | {seconds:.1f} | {target:g} | {status} |")
    return lines


def write_summary(path: Path, job: str, result: Assessment) -> None:
    lines = ["## CI timing summary", "", f"Job: `{job}` — {'FAIL' if result.errors else 'PASS'}", ""]
    lines.extend(timing_table(result.rows))
    for title, messages in (("Errors", result.errors), ("Warnings", result.warnings)):
        if messages:
            lines.extend(["", f"### {title}", "", *(f"- {message}" for message in messages)])
    with path.open("a", encoding="utf-8") as output:
        output.write("\n".join(lines) + "\n")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--job", required=True)
    parser.add_argument("--report", type=Path, action="append", default=[])
    parser.add_argument("--phase-report", type=Path, action="append", default=[])
    parser.add_argument("--cache-report", type=Path, action="append", default=[])
    parser.add_argument("--skip-phase", action="append", default=[])
    parser.add_argument("--registry", type=Path, default=DEFAULT_REGISTRY)
    parser.add_argument("--summary", type=Path)
    args = parser.parse_args(argv)
    if not args.report and not args.phase_report:
        parser.error("at least one --report or --phase-report is required")
    result = Assessment()
    try:
        durations = load_reports(args.report)
        phases = load_phase_reports(args.phase_report)
        cache_reports = load_cache_reports(args.cache_report)
        entries, budgets = load_registry(args.registry)
        result = check(args.job, durations, entries)
        phase_result = check_phases(
            args.job, phases, budgets, cache_reports=cache_reports, skip_phases=set(args.skip_phase)
        )
        result.errors.extend(phase_result.errors)
        result.warnings.extend(phase_result.warnings)
        result.rows.extend(phase_result.rows)
    except (RegistryError, ValueError) as error:
        result.errors.append(str(error))
    for level, messages in (("warning", result.warnings), ("error", result.errors)):
        for message in messages:
            # Escape Actions command data: a parametrized nodeid may contain a newline.
            message = message.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
            print(f"::{level}::{message}")
    print("\n".join(timing_table(result.rows)))
    if args.summary:
        try:
            write_summary(args.summary, args.job, result)
        except OSError as error:
            print(f"::error::{args.summary}: cannot write summary: {error}")
            return 1
    print(f"check_test_durations: {'FAIL' if result.errors else 'OK'} for job {args.job!r} "
          f"({len(result.warnings)} warning(s), {len(result.errors)} error(s))")
    return int(bool(result.errors))


if __name__ == "__main__":
    sys.exit(main())
