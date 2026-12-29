#!/usr/bin/env python3
"""Collect a short Metal trend sample and prepare its separate Pages chart."""

from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import subprocess


PLATFORM = "macOS ARM64"


def validate(sample: dict) -> dict:
    """Reject fallback, incomplete windows and unusable chart values."""
    if (sample.get("mode") != "multi" or sample.get("backend") != "metal"
            or sample.get("fell_back") is not False):
        raise ValueError("Expected a Metal multi pass without fallback")
    if sample.get("rate_basis") != "drain_aligned":
        raise ValueError("Expected a drain-aligned measurement")
    for key in ("rays_per_sec", "window_sec", "window_rays", "n_drains_in_window"):
        value = sample.get(key)
        if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value) or value <= 0:
            raise ValueError(f"Invalid positive measurement: {key}")
    if sample["n_drains_in_window"] < 10:
        raise ValueError("Expected at least ten complete drain windows")
    return sample


def parse_stdout(stdout: str) -> dict:
    samples = [json.loads(line.removeprefix("[BENCHMARK] "))
               for line in stdout.splitlines() if line.startswith("[BENCHMARK] ")]
    if len(samples) != 1:
        raise ValueError(f"Expected exactly one [BENCHMARK] sample, got {len(samples)}")
    return validate(samples[0])


def collect(binary: Path, config: Path, out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    result = out_dir / "metal-result.json"
    result.unlink(missing_ok=True)
    document = json.loads(config.read_text(encoding="utf-8"))
    # Same scene as the CPU curves; only the stop condition changes. The CLI
    # warms the GPU, measures ten full drains and stops the infinite session.
    document["scene"]["ray_num"] = "infinite"
    infinite = out_dir / "metal-config.json"
    infinite.write_text(json.dumps(document) + "\n", encoding="utf-8")
    env = dict(os.environ)
    env.pop("LUMICE_TRACE_BACKEND", None)  # --backend is authoritative for this invocation.
    with (out_dir / "metal-stdout.txt").open("w", encoding="utf-8") as log:
        proc = subprocess.run(
            [str(binary.resolve()), "benchmark", "-f", str(infinite), "--backend", "metal"],
            stdout=log, stderr=subprocess.STDOUT, env=env, timeout=55, check=False,
        )
    if proc.returncode:
        raise ValueError(f"Metal benchmark exited {proc.returncode}; see metal-stdout.txt")
    sample = parse_stdout((out_dir / "metal-stdout.txt").read_text(encoding="utf-8"))
    sample["platform"] = PLATFORM
    result.write_text(json.dumps(sample, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    print(result.read_text(encoding="utf-8"))


def transform(source: Path, output: Path, summary: Path) -> None:
    output.unlink(missing_ok=True)
    sample = validate(json.loads(source.read_text(encoding="utf-8")))
    if sample.get("platform") != PLATFORM:
        raise ValueError("Unexpected Metal benchmark platform")
    entries = [{"name": PLATFORM, "unit": "rays/sec", "value": sample["rays_per_sec"],
                "extra": f"Metal; bench_config; {sample['n_drains_in_window']} drain windows"}]
    output.write_text(json.dumps(entries, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    with summary.open("a", encoding="utf-8") as stream:
        stream.write("\n### Metal GPU Throughput\n\n"
                     "| Platform | Backend | Rays/sec | Window (s) | Status |\n"
                     "|----------|---------|----------|------------|--------|\n"
                     f"| {PLATFORM} | metal | {sample['rays_per_sec']:,.0f} | "
                     f"{sample['window_sec']:.3f} | OK (no fallback) |\n")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    run = commands.add_parser("collect")
    run.add_argument("--binary", type=Path, required=True)
    run.add_argument("--config", type=Path, required=True)
    run.add_argument("--out-dir", type=Path, required=True)
    chart = commands.add_parser("transform")
    chart.add_argument("--input", type=Path, required=True)
    chart.add_argument("--output", type=Path, required=True)
    chart.add_argument("--summary", type=Path, required=True)
    args = parser.parse_args()
    if args.command == "collect":
        collect(args.binary, args.config, args.out_dir)
    else:
        transform(args.input, args.output, args.summary)


if __name__ == "__main__":
    main()
