"""Lamp parity on real GPU routes; replica uncertainty is measured, not tonemapped away."""

import copy
import json
import os
import platform

import numpy as np
import pytest

from test.e2e._divergent_cases import lamp_scene
from test.e2e._parity_metrics import _block_mean
from test.e2e.capi_runner import run_scene_capi_buffered

_GPU = "metal" if platform.system() == "Darwin" else "cuda"
_AVAILABLE = platform.system() == "Darwin" or (
    platform.system() in ("Linux", "Windows") and os.environ.get("LUMICE_HAS_CUDA") == "1"
)
_SEEDS = (42, 137, 881)
_CASES = ("wide", "wide_smooth", "plate", "column", "sphere", "overhead", "smooth_azimuth", "clipped", "adaptive")


def _run(doc, path, backend, seed):
    path.write_text(json.dumps(doc))
    result = run_scene_capi_buffered(str(path), sim_seed=seed, backend=backend, timeout_sec=180)
    assert result.routed_backend == backend and not result.fell_back, (
        backend, result.routed_backend, result.fell_back, result.log_lines[-20:]
    )
    assert np.isfinite(result.flt_buf).all()
    return result


def _assert_replica_parity(cpu, gpu):
    # Compare integrated flux AND the sky distribution. The replicas estimate
    # Monte Carlo uncertainty independently on both implementations. A numerical
    # allowance covers the existing float shader/LUT target, not missing energy.
    a = np.stack([_block_mean(r.flt_buf, 8, 8)[:, :, 1] for r in cpu])
    b = np.stack([_block_mean(r.flt_buf, 8, 8)[:, :, 1] for r in gpu])
    ea, eb = a.sum(axis=(1, 2)), b.sum(axis=(1, 2))
    assert ea.min() > 0 and eb.min() > 0
    uncertainty = np.sqrt((ea.var(ddof=1) + eb.var(ddof=1)) / len(_SEEDS))
    scale = 0.5 * (ea.mean() + eb.mean())
    assert abs(ea.mean() - eb.mean()) <= 5 * uncertainty + 0.005 * scale, (ea, eb, uncertainty)
    spatial_noise = ((a.var(axis=0, ddof=1) + b.var(axis=0, ddof=1)) / len(_SEEDS)).sum()
    spatial_error = np.square(a.mean(axis=0) - b.mean(axis=0)).sum()
    assert spatial_error <= 20 * spatial_noise + (0.005 * scale) ** 2, (spatial_error, spatial_noise)
    print(f"lamp {_GPU}: CPU flux={ea}, GPU flux={eb}, SE={uncertainty:g}, "
          f"spatial error/noise={spatial_error:g}/{spatial_noise:g}")
    for r in (*cpu, *gpu):
        assert r.emitted_energy == pytest.approx(cpu[0].emitted_energy, rel=1e-4)


@pytest.mark.slow
@pytest.mark.skipif(not _AVAILABLE, reason="requires a real Metal or enabled CUDA host")
@pytest.mark.parametrize("case", _CASES)
def test_divergent_cpu_gpu_parity(case, tmp_path):
    # Nonuniform CPU laws construct the independent adaptive-quadrature oracle
    # per physics batch. The dense-law accuracy is pinned by density probes;
    # these small replicas exercise end-to-end routing/weighting within runtime budgets.
    rays = 1024 if case == "wide_smooth" else (
        8192 if case in ("plate", "column", "sphere", "smooth_azimuth") else 262144
    )
    doc = lamp_scene(case, ray_num=rays)
    cpu, gpu = [], []
    for seed in _SEEDS:
        cpu.append(_run(doc, tmp_path / "scene.json", "legacy", seed))
        gpu.append(_run(doc, tmp_path / "scene.json", _GPU, seed))
    _assert_replica_parity(cpu, gpu)
    if case == "adaptive":
        proportional = copy.deepcopy(doc)
        proportional["scene"]["ray_allocation"] = "proportional"
        reference = [_run(proportional, tmp_path / "proportional.json", _GPU, seed) for seed in _SEEDS]
        _assert_replica_parity(reference, gpu)


@pytest.mark.slow
@pytest.mark.skipif(not _AVAILABLE, reason="requires a real Metal or enabled CUDA host")
def test_divergent_multilayer_is_exactly_single_scattering(tmp_path):
    doc = lamp_scene("wide", ray_num=32768)
    single = _run(doc, tmp_path / "scene.json", _GPU, 42)
    doc["scene"]["scattering"][0]["prob"] = 1.0
    doc["scene"]["scattering"].append(copy.deepcopy(doc["scene"]["scattering"][0]))
    multiple = _run(doc, tmp_path / "scene.json", _GPU, 42)
    np.testing.assert_allclose(multiple.flt_buf, single.flt_buf, rtol=3e-5, atol=1e-9)
    assert multiple.emitted_energy == single.emitted_energy
    assert multiple.crystal_num == single.crystal_num
