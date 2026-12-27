"""CPU-only decision and protocol controls for the native Metal D1 gate."""

import json
import subprocess

import pytest

from test.e2e import _metal_throughput as gate
from test.e2e.benchmark_cli import BenchmarkResult
from test.e2e.runner import get_project_root


def measurement(backend="metal", rate=15e6):
    row = dict(backend=backend, fell_back=False, rays_per_sec=rate, workers=12,
               rate_basis="steady", active_sec=1.5)
    if backend == "metal":
        row.update(workers=1, rate_basis="drain_aligned", window_rays=20971520,
                   window_sec=1.398, n_drains_in_window=10)
    return BenchmarkResult(passes={"multi": row})


@pytest.mark.parametrize("cpu_rate", [6e6, 12e6, 14.99e6, 15e6])
def test_cpu_only_gains_do_not_fail_stable_metal_above_binding_parity(
    monkeypatch, tmp_path, cpu_rate
):
    assert run_gate(monkeypatch, tmp_path, 15e6, cpu_rate) >= 1.0


def run_gate(monkeypatch, tmp_path, metal_rate, cpu_rate):
    config = tmp_path / "scene.json"
    fixture = get_project_root() / "test/e2e/configs/ms_multi_crystal_filtered_bd.json"
    original = json.loads(fixture.read_text())
    config.write_text(json.dumps(original))
    calls = []

    def fake_run(path, backend_env, timeout):
        assert backend_env in (None, "metal")
        cfg = json.loads(path.read_text())
        backend = "metal" if backend_env == "metal" else "cpu"
        budget = "infinite" if backend == "metal" else original["scene"]["ray_num"]
        assert cfg == {**original, "scene": {**original["scene"], "ray_num": budget}}
        assert timeout == 240
        calls.append(backend)
        return measurement(backend, metal_rate if backend == "metal" else cpu_rate)

    monkeypatch.setattr(gate, "run_benchmark", fake_run)
    ratio = gate.run_heavy_gate(config, tmp_path, 240)
    assert calls == ["cpu", "metal", "metal", "cpu", "cpu", "metal", "metal", "cpu",
                     "cpu", "metal"]
    assert json.loads(config.read_text()) == original
    return ratio


@pytest.mark.parametrize("metal_rate,cpu_rate", [(14.99e6, 15e6), (1.5e6, 12e6)])
def test_slower_than_parity_and_catastrophic_metal_fail(monkeypatch, tmp_path, metal_rate, cpu_rate):
    with pytest.raises(AssertionError, match="D1 throughput regression"):
        run_gate(monkeypatch, tmp_path, metal_rate, cpu_rate)


@pytest.mark.parametrize("backend,basis", [("metal", "drain_aligned"), ("cpu", "steady")])
@pytest.mark.parametrize("value", [0, -1, float("nan"), float("inf"), None, "15000000", True])
def test_invalid_rates_never_enter_aggregation(backend, basis, value):
    r = measurement(backend)
    r.multi["rays_per_sec"] = value
    with pytest.raises(AssertionError, match="invalid measurement: rays_per_sec"):
        gate.assert_metal_measurement(r, backend, basis, "unit")


@pytest.mark.parametrize("field,value", [
    ("window_sec", 0), ("window_rays", None), ("n_drains_in_window", 9),
    ("n_drains_in_window", 10.5), ("rate_basis", "wall_fallback"),
    ("rate_basis", "active_short"), ("rate_basis", "too_few_drains"),
])
def test_invalid_drain_evidence_is_a_measurement_failure(field, value):
    r = measurement()
    r.multi[field] = value
    with pytest.raises(AssertionError, match="invalid measurement"):
        gate.assert_metal_measurement(r, "metal", "drain_aligned", "unit")


@pytest.mark.parametrize("field,value", [("active_sec", 0), ("workers", 1), ("workers", 1.5)])
def test_legacy_denominator_requires_real_multi_worker_steady_measurement(field, value):
    r = measurement("cpu")
    r.multi[field] = value
    with pytest.raises(AssertionError, match="invalid measurement"):
        gate.assert_metal_measurement(r, "cpu", "steady", "unit")


@pytest.mark.parametrize("field,value", [("backend", "cpu"), ("fell_back", True), ("fell_back", None)])
def test_device_identity_is_checked_independently_of_a_good_ratio(field, value):
    r = measurement(rate=1e12)
    r.multi[field] = value
    with pytest.raises(AssertionError, match="comparison is meaningless"):
        gate.assert_metal_measurement(r, "metal", "drain_aligned", "unit")


def test_nonzero_exit_and_missing_pass_are_not_samples():
    r = measurement()
    r.returncode = 1
    with pytest.raises(AssertionError, match="benchmark exited 1"):
        gate.assert_metal_measurement(r, "metal", "drain_aligned", "unit")
    with pytest.raises(RuntimeError, match="no .* multi pass"):
        gate.assert_metal_measurement(BenchmarkResult(), "metal", "drain_aligned", "unit")


def test_timeout_is_not_retried_or_treated_as_a_sample(monkeypatch, tmp_path):
    calls = []

    def timed_out(*args):
        calls.append(args)
        raise subprocess.TimeoutExpired("Lumice benchmark", 240)

    monkeypatch.setattr(gate, "run_benchmark", timed_out)
    config = get_project_root() / "test/e2e/configs/ms_multi_crystal_filtered_bd.json"
    with pytest.raises(subprocess.TimeoutExpired):
        gate.run_heavy_gate(config, tmp_path, 240)
    assert len(calls) == 1


def test_one_invalid_sample_is_not_hidden_by_the_other_four(monkeypatch, tmp_path):
    calls = []

    def fake_run(path, backend_env, timeout):
        calls.append(backend_env)
        r = measurement("metal" if backend_env else "cpu")
        if len(calls) == 7:
            r.multi["rays_per_sec"] = 0
        return r

    monkeypatch.setattr(gate, "run_benchmark", fake_run)
    config = get_project_root() / "test/e2e/configs/ms_multi_crystal_filtered_bd.json"
    with pytest.raises(AssertionError, match="invalid measurement"):
        gate.run_heavy_gate(config, tmp_path, 240)
    assert len(calls) == 7


def test_merged_cpu_gain_example_keeps_binding_d1(monkeypatch, tmp_path):
    # PR #890's recorded medians demonstrate the old 1.5x proxy's invalid interval.
    # These are decision-only inputs, not a claim about their original rate basis.
    ratio = run_gate(monkeypatch, tmp_path, 14_535_826.45, 12_561_100.25)
    assert 1.0 <= ratio < 1.5
