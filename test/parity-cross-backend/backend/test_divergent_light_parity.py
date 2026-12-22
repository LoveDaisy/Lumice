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


_BACKENDS = ["legacy", pytest.param(_GPU, marks=pytest.mark.skipif(
    not _AVAILABLE, reason="requires Metal or CUDA"))]


def _horizontal_plate(n):
    doc = lamp_scene("plate", ray_num=n)
    doc["crystal"][0]["axis"]["zenith"] = 0
    doc["crystal"][0]["shape"]["height"] = .35
    doc["scene"]["max_hits"] = 4
    light = doc["scene"]["light_source"]
    light.update(altitude=15, azimuth=0, distance=20, radius=.15,
                 range=60, z_min=-1.6, extinction=.001)
    doc["filter"] = [dict(id=1, type="raypath", raypath=[3, 6], symmetry="PD")]
    doc["scene"]["scattering"][0]["entries"][0]["filter"] = 1
    render = doc["render"][0]
    render["resolution"] = [720, 360]
    render["view"]["elevation"] = 0
    return doc


@pytest.mark.slow
@pytest.mark.parametrize("backend", _BACKENDS)
def test_basal_transmission_at_horizon(backend, tmp_path):
    n = 65536
    doc = _horizontal_plate(n)
    doc["render"][0]["ev_mode"] = "relative"
    light = doc["scene"]["light_source"]
    light["radius"] = 0
    for entry in (1, 2):
        doc["filter"][0].update(raypath=[entry, 3 - entry], symmetry="")
        for altitude in (0, 1e-6, -1e-6):
            light["altitude"] = altitude
            result = _run(doc, tmp_path / "point.json", backend, 1847)
            assert result.emitted_energy == n
            # A spurious grazing contribution is tiny in XYZ but visible
            # at full brightness when the same light sets the sky anchor.
            visible = altitude > 0 if entry == 1 else altitude < 0
            if visible:
                assert (result.flt_buf.sum(axis=(0, 1)) > 0).all()
                assert result.anchor_l99_sky > 0 and result.rgb_buf.any()
            else:
                assert not result.flt_buf.any() and result.anchor_l99_sky == 0
                assert not result.rgb_buf.any()


@pytest.mark.slow
@pytest.mark.parametrize("backend", _BACKENDS)
def test_ball_transmission_radius_limit(backend, tmp_path):
    n = 65536
    doc = _horizontal_plate(n)
    light = doc["scene"]["light_source"]
    # Independent binary32 rounding puts distance / 10 below the intended
    # boundary for 3.3 and 19.8, and above it for 1.2.
    for distance, radius in ((3.3, .33), (19.8, 1.98), (1.2, .12), (1, .1), (3, .3), (10, 1), (20, 2)):
        light.update(distance=distance, radius=radius, z_min=-60, extinction=0)
        result = _run(doc, tmp_path / "boundary.json", backend, 1847)
        assert any("lamp transmission mask=252" in line for line in result.log_lines), light
        assert result.emitted_energy == n and result.anchor_l99_sky > 0
        # The unclipped segment scales with distance, the geometric
        # attenuation with its inverse square. The solid angle is fixed.
        y = result.flt_buf[:, :, 1].sum(dtype=float)
        assert y * distance / n == pytest.approx(.0462, rel=.02)

        light["radius"] = float(np.nextafter(np.float32(radius), np.float32(np.inf)))
        outside = _run(doc, tmp_path / "outside.json", backend, 1847)
        assert outside.emitted_energy == n
        assert not any("lamp transmission mask=" in line for line in outside.log_lines), light


@pytest.mark.slow
@pytest.mark.parametrize("backend", _BACKENDS)
def test_parallel_face_transmission(backend, tmp_path):
    """A pure two-hit selection must light both planes even with no residual exits."""
    n = 262147  # Includes a short final dispatch.
    doc = _horizontal_plate(n)
    light = doc["scene"]["light_source"]
    result = _run(doc, tmp_path / "ball.json", backend, 1847)
    y = result.flt_buf[:, :, 1].astype(float) * (2e6 / n)
    # Integrating the uniform-volume sphere along eye rays gives a
    # chord-length density. The two rows differ in projected overlap.
    assert result.emitted_energy == n
    # At 555 nm the full-view primary landed sum equals Y. The C API
    # exposes this scalar divided by the fixed scale and pixel count.
    assert result.snapshot_intensity * .08 * y.size == pytest.approx(y.sum() * n / 2e6, rel=1e-4)
    assert y.sum() == pytest.approx(4529.09, rel=.003)
    assert np.count_nonzero(y) == 4
    np.testing.assert_allclose(y[149:151, 359:361], [[1118.455] * 2, [1146.09] * 2], rtol=.06)
    assert result.anchor_l99_sky / n == pytest.approx(1.778, rel=.06)

    light.update(radius=0)
    point = _run(doc, tmp_path / "point.json", backend, 1847)
    assert np.count_nonzero(point.flt_buf[:, :, 1]) == 1
    assert point.flt_buf[150, 360, 1] * 2e6 / n == pytest.approx(4529.063, rel=.003)
    assert point.anchor_l99_sky / n == pytest.approx(4.638, rel=.003)

    # Even at the sphere's lower rim the vertical displacement inside
    # the crystal exceeds its height. An unconditional lamp disc fails.
    light.update(altitude=30, radius=.15)
    dark = _run(doc, tmp_path / "dark.json", backend, 1847)
    assert dark.emitted_energy == n
    assert not dark.flt_buf.any() and dark.anchor_l99_sky == 0
