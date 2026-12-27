"""Metal throughput measurements with explicit routing and rate-basis contracts.

D1 compares sustained Metal with real legacy CPU multi-worker throughput at 1.0.
The former C2 1.5x CPU sanity proxy drifted whenever CPU improved (including
buffer reuse documented in d7d761863 and the CPU tracing changes in PRs #888–890).
Routing, valid measurements, D1 and the subprocess timeout cover the intended
fallback, catastrophic slowdown and hang failure modes without that proxy.
"""

from __future__ import annotations

import json
import math
import statistics
from pathlib import Path

from test.e2e.benchmark_cli import BenchmarkResult, run_benchmark

N_REPS = 3
METAL_RAYS = 200_000_000
MIN_METAL_WINDOW_SEC = 7.0
D1_GATE = 1.0


def _rounded_ray_bounds(rate: float, seconds: float) -> tuple[float, float]:
    """Ray-count interval implied by independent CLI rounding of rate and time."""
    low = max(0.0, rate - 0.05) * max(0.0, seconds - 0.0005)
    high = (rate + 0.05) * (seconds + 0.0005)
    return math.nextafter(low, -math.inf), math.nextafter(high, math.inf)


def assert_metal_measurement(
    result: BenchmarkResult, expected_backend: str, basis: str, label: str
) -> None:
    """Fail closed before aggregation; invalid observations cannot vote on performance.

    Used only by Metal gates; CUDA keeps its existing measurement protocol.
    """
    assert result.returncode == 0, (
        f"{label}: invalid measurement: benchmark exited {result.returncode}; "
        f"stderr tail: {result.stderr[-400:]!r}"
    )
    row = result.multi  # Missing multi is an error, never a zero-valued sample.
    assert row.get("backend") == expected_backend and row.get("fell_back") is False, (
        f"{label}: requested {expected_backend}, backend={row.get('backend')!r}, "
        f"fell_back={row.get('fell_back')!r}; throughput comparison is meaningless."
    )
    assert result.multi_basis == basis, (
        f"{label}: invalid measurement: rate_basis={result.multi_basis!r}, expected {basis!r}"
    )
    fields = ["rays_per_sec"]
    if basis == "drain_aligned":
        fields += ["window_rays", "window_sec", "n_drains_in_window"]
    else:
        fields += ["active_sec", "workers", "rays"]
    for field in fields:
        value = row.get(field)
        assert (isinstance(value, (int, float)) and not isinstance(value, bool)
                and math.isfinite(value) and value > 0), (
            f"{label}: invalid measurement: {field}={value!r}; expected finite positive number"
        )
    if basis == "steady":
        assert isinstance(row["rays"], int), (
            f"{label}: invalid measurement: rays={row['rays']!r}; expected positive integer"
        )
        # Both finite estimators exclude the first observed chunk. Its size is
        # not printed, so exact reconstruction is unavailable, but the inferred
        # active rays cannot exceed the total count on either backend.
        min_rays, _ = _rounded_ray_bounds(row["rays_per_sec"], row["active_sec"])
        assert min_rays <= row["rays"], (
            f"{label}: invalid measurement: steady rate/window implies more than "
            f"the total {row['rays']} rays"
        )
    if basis == "drain_aligned":
        drains = row["n_drains_in_window"]
        assert isinstance(drains, int) and drains >= 10, (
            f"{label}: invalid measurement: requires at least 10 whole drain windows, got {drains}"
        )
        # EstimateBenchmarkRate divides this exact ray count by the window time.
        # The CLI rounds rate to 0.1 rays/s and time to 1 ms independently;
        # require overlapping rounding intervals, rather than a relative tolerance.
        rate, seconds, rays = row["rays_per_sec"], row["window_sec"], row["window_rays"]
        min_rays, max_rays = _rounded_ray_bounds(rate, seconds)
        assert isinstance(rays, int) and min_rays <= rays <= max_rays, (
            f"{label}: invalid measurement: inconsistent drain window: "
            f"{rays} rays / {seconds}s contradicts {rate} rays/s "
            "at CLI rounding precision (0.1 rays/s, 1 ms)"
        )
    elif expected_backend == "metal":
        assert (isinstance(row["workers"], int) and row["workers"] == 1
                and isinstance(row["rays"], int) and row["rays"] >= METAL_RAYS
                and row["active_sec"] >= MIN_METAL_WINDOW_SEC), (
            f"{label}: invalid measurement: sustained Metal requires a single engine "
            f"and at least {METAL_RAYS} rays / {MIN_METAL_WINDOW_SEC}s active window"
        )
    else:
        assert isinstance(row["workers"], int) and row["workers"] > 1, (
            f"{label}: invalid measurement: legacy denominator must use real multi-worker CPU"
        )


def run_heavy_gate(config: Path, tmp_dir: Path, timeout_sec: int) -> float:
    """Three fixed interleaved pairs; compare medians without retrying or trimming.

    GPU uses 200M rays to span the boost transient (performance-testing.md §1.B).
    CPU retains the committed finite fixture and the CLI's real legacy multi-worker pass;
    its single-worker pass warms the CPU before each measured multi pass.
    Alternating pair order balances which backend follows the other.
    """
    gpu_config = tmp_dir / f"{config.stem}.200M.json"
    cfg = json.loads(config.read_text(encoding="utf-8"))
    cfg["scene"]["ray_num"] = METAL_RAYS
    gpu_config.write_text(json.dumps(cfg), encoding="utf-8")
    arms = {"legacy": (config, None, "cpu", "steady"),
            "metal": (gpu_config, "metal", "metal", "steady")}
    samples = {arm: [] for arm in arms}
    for rep in range(N_REPS):
        order = ("legacy", "metal") if rep % 2 == 0 else ("metal", "legacy")
        for arm in order:
            path, backend_env, backend, basis = arms[arm]
            result = run_benchmark(path, backend_env, timeout_sec)
            assert_metal_measurement(result, backend, basis, f"{config.stem} {arm} rep {rep + 1}")
            samples[arm].append(result.multi_rps)
            print(f"[throughput-sample] {config.stem} rep={rep + 1}/{N_REPS} "
                  f"arm={arm} row={json.dumps(result.multi, sort_keys=True)}")
    medians = {arm: statistics.median(values) for arm, values in samples.items()}
    ratio = medians["metal"] / medians["legacy"]
    for arm, values in samples.items():
        cov = statistics.stdev(values) / statistics.mean(values)
        print(f"[throughput] {config.stem} {arm}: median={medians[arm]:.0f} "
              f"CoV={cov:.3f} min={min(values):.0f} max={max(values):.0f} n={len(values)}")
    print(f"[throughput] {config.stem}: legacy_multi={medians['legacy']:.0f} "
          f"metal_multi={medians['metal']:.0f} ratio={ratio:.3f} "
          f"(legacy_basis=steady, metal_basis=steady, metal_rays={METAL_RAYS}; D1 gate>={D1_GATE})")
    assert ratio >= D1_GATE, (
        f"{config.stem}: D1 throughput regression ratio={ratio:.3f} < {D1_GATE} — "
        "sustained Metal no longer matches real legacy multi-worker CPU."
    )
    return ratio
