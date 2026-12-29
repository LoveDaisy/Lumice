"""End-to-end lamp parity, device drains and independent physical integrals.

Allocation permutations and moment accounting belong to LampRayAllocation and
LampTransmission in CTest; device moments belong to DivergentAllocation.
Physical oracles run once per host: legacy on CPU-only hosts, the real device
on GPU hosts. CPU/GPU comparisons below always retain both implementations.
"""

import copy
import json
import os
import platform
from functools import lru_cache

import numpy as np
import pytest

from test.e2e._divergent_cases import lamp_scene
from test.e2e._parity_metrics import _block_mean
from test.e2e.capi_runner import run_scene_capi_buffered, run_scene_sequence_capi_buffered

_GPU = "metal" if platform.system() == "Darwin" else "cuda"
_AVAILABLE = platform.system() == "Darwin" or (
    platform.system() in ("Linux", "Windows") and os.environ.get("LUMICE_HAS_CUDA") == "1"
)
_SEEDS = (42, 137, 881)
_CASES = ("wide", "wide_smooth", "plate", "column", "sphere", "overhead", "smooth_azimuth", "clipped", "adaptive")


def _run(doc, path, backend, seed, **kwargs):
    path.write_text(json.dumps(doc))
    result = run_scene_capi_buffered(str(path), sim_seed=seed, backend=backend, timeout_sec=180, **kwargs)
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
    # Exercise the common residual domain: independent transmission requires
    # exactly one configured layer and a lamp radius no greater than D/10.
    doc["scene"]["light_source"]["radius"] = 1.1
    single = _run(doc, tmp_path / "scene.json", _GPU, 42)
    doc["scene"]["scattering"][0]["prob"] = 1.0
    doc["scene"]["scattering"].append(copy.deepcopy(doc["scene"]["scattering"][0]))
    multiple = _run(doc, tmp_path / "scene.json", _GPU, 42)
    np.testing.assert_allclose(multiple.flt_buf, single.flt_buf, rtol=3e-5, atol=1e-9)
    assert multiple.emitted_energy == single.emitted_energy
    assert multiple.crystal_num == single.crystal_num


_ORACLE_BACKENDS = [_GPU if _AVAILABLE else "legacy"]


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
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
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


def _level_column(n):
    doc = _horizontal_plate(n)
    doc["crystal"][0]["axis"]["zenith"] = 90
    doc["crystal"][0]["shape"]["height"] = 1
    doc["scene"]["light_source"].update(altitude=0, radius=0, range=0, extinction=0)
    doc["filter"][0]["raypath"] = [3, 1, 6]
    return doc


@pytest.mark.slow
@pytest.mark.parametrize("prefix, seed, expected", [(0, 3245, .001205746), (128, 54843, .00537124)])
def test_segmentless_lamp_batch(tmp_path, monkeypatch, prefix, seed, expected):
    """The last aimed root has no literal trace, but owns its direct projection."""
    monkeypatch.setenv("LUMICE_DISPATCH_RAY_NUM", "128")

    def measure(n):
        doc = _level_column(n)
        doc["filter"][0]["raypath"] = [3, 6]
        result = _run(doc, tmp_path / "segmentless.json", "legacy", seed)
        assert result.emitted_energy == n
        assert any("CPU lamp paths=6" in line for line in result.log_lines)
        assert any("lamp transmission mask=252" in line for line in result.log_lines)
        if n == 1:
            assert any("first batch consumed (0 ray segments)" in line for line in result.log_lines)
        return np.array([result.flt_buf[:, :, 1].sum(dtype=float),
                         result.snapshot_intensity * .08 * 720 * 360, result.anchor_l99_sky / 2048])

    # Fixed-seed increments from the original float exit stream at 555 nm.
    before = measure(prefix) if prefix else 0
    np.testing.assert_allclose(measure(prefix + 1) - before, expected, rtol=1e-4)


@pytest.mark.slow
@pytest.mark.skipif(not _AVAILABLE, reason="requires Metal or CUDA")
def test_faint_lamp_drain_windows(tmp_path, monkeypatch):
    """A single device drain can be below float range in every pixel."""
    n = 1 << 20
    doc = _level_column(n)
    doc["crystal"][0]["shape"]["height"] = 6e15
    doc["scene"]["light_source"]["radius"] = 2
    doc["filter"][0].update(raypath=[1, 2], symmetry="")
    images = []
    for batches in (64, 1):
        monkeypatch.setenv("LUMICE_XYZ_DRAIN_BATCHES", str(batches))
        result = _run(doc, tmp_path / "weak.json", _GPU, 617)
        assert result.emitted_energy == n
        assert any("lamp transmission mask=1" in line for line in result.log_lines)
        images.append(result.flt_buf[:, :, 1].copy())
    # The chord marginal below scales as 1/(radius * height^3).
    expected = 7.416e-19 * (1e8 / 6e15)**3 * (.15 / 2) * n / 2e6
    assert images[0].sum(dtype=float) == pytest.approx(expected, rel=.15, abs=0)
    np.testing.assert_array_equal(*images)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_tall_column_basal_transmission(backend, tmp_path):
    """A sub-float azimuth interval must carry its mass at any lamp bearing."""
    path = [1, 2]
    n = 65536
    doc = _level_column(n)
    doc["crystal"][0]["shape"]["height"] = 1e8
    doc["filter"][0].update(raypath=path, symmetry="")
    for azimuth in (90, 0):
        doc["scene"]["light_source"]["azimuth"] = azimuth
        result = _run(doc, tmp_path / "tall.json", backend, 617)
        assert result.emitted_energy == n
        assert any(f"lamp transmission mask={path[0]}" in line for line in result.log_lines)
        # Quadrature of the translated hexagon intersection over relative
        # azimuth and roll, for one directed base and two million roots.
        y = result.flt_buf[:, :, 1].sum()
        assert y * 2e6 / n == pytest.approx(6.706e-13, rel=.05, abs=0)
        assert result.snapshot_intensity * .08 * 720 * 360 == pytest.approx(y, rel=1e-4, abs=0)
        assert result.anchor_l99_sky == pytest.approx(y * 2048, rel=1e-4, abs=0)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_tall_column_polar_sides(backend, tmp_path):
    """The polar cap integral must leave ordinary side transmission intact."""
    altitude = 90
    doc = _level_column(65536)
    # Keep the pole inside the map. With a level rectangular camera,
    # the nadir can project to the exclusive lower image boundary.
    doc["render"][0]["view"]["elevation"] = altitude / 3
    doc["scene"]["max_hits"] = 2
    doc["scene"]["light_source"].pop("z_min")
    doc["scene"]["light_source"]["altitude"] = altitude
    doc["crystal"][0]["axis"]["zenith"] = dict(type="gauss", mean=90, std=1)
    doc["crystal"][0]["shape"]["height"] = 1e14
    doc["filter"][0]["raypath"] = [3, 6]
    sides = _run(doc, tmp_path / "sides.json", backend, 617)
    doc["filter"] = []
    doc["scene"]["scattering"][0]["entries"][0].pop("filter")
    ordinary = _run(doc, tmp_path / "ordinary.json", backend, 617)
    assert sides.emitted_energy == ordinary.emitted_energy == 65536
    assert any("lamp transmission mask=255" in line for line in ordinary.log_lines)
    peak = sides.flt_buf[:, :, 1].max()
    assert peak == pytest.approx(706, rel=.02)
    assert ordinary.flt_buf[:, :, 1].max() == pytest.approx(peak, rel=.04)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
@pytest.mark.parametrize("law, expected", [("gauss_legacy", 3.156e-24), ("gauss", 7.978e-37)])
def test_tall_column_polar_base(backend, tmp_path, law, expected):
    """Both folded sheets reach the pole. Only the area law has a radial Jacobian."""
    doc = _level_column(65536)
    doc["scene"]["light_source"].pop("z_min")
    doc["crystal"][0]["axis"]["zenith"] = dict(type=law, mean=0, std=1)
    doc["crystal"][0]["shape"]["height"] = 1e14
    # Legacy multiplies the horizontal integral by sqrt(2*pi)/sigma.
    # For area weighting, use the squared base area times (n_ice/h)^2
    # and the pole density 1/(2*pi*sigma^2) to leading order.
    for altitude, path in ((90, [1, 2]), (-90, [2, 1])):
        doc["render"][0]["view"]["elevation"] = altitude / 3
        doc["scene"]["light_source"]["altitude"] = altitude
        doc["filter"][0].update(raypath=path, symmetry="")
        result = _run(doc, tmp_path / "pole.json", backend, 617)
        assert result.emitted_energy == 65536
        assert any(f"lamp transmission mask={path[0]}" in line for line in result.log_lines)
        y = result.flt_buf[:, :, 1].sum(dtype=float)
        assert y == pytest.approx(expected, rel=.06, abs=0)
        assert result.anchor_l99_sky == pytest.approx(y * 2048, rel=1e-4, abs=0)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_tall_column_subnormal_batch(backend, tmp_path):
    """At 20 m even the largest single attempt rounds to float zero."""
    doc = _level_column(65536)
    doc["crystal"][0]["shape"]["height"] = 1.1e22
    doc["filter"][0].update(raypath=[1, 2], symmetry="")
    values = []
    for distance in (.002, 20):
        doc["scene"]["light_source"]["distance"] = distance
        result = _run(doc, tmp_path / "distance.json", backend, 617)
        assert result.emitted_energy == 65536
        assert any("lamp transmission mask=1" in line for line in result.log_lines)
        values.append(result.flt_buf[:, :, 1].sum(dtype=float))
    # No clipping or extinction. The line integral scales as 1/d.
    assert values[0] == pytest.approx(1.816e-38, rel=.05, abs=0)
    assert values[1] == pytest.approx(values[0] * 1e-4, rel=.002, abs=0)
    # The published anchor rounds the 8x8 mean to float before dividing
    # by the pixel solid angle. At this scale the mean is about 20 ulps.
    assert result.anchor_l99_sky == float(np.float32(values[1] / 64)) * 131072

    # Distinct directions from a ball can also share a pixel. Integrate
    # the chord marginal as in the latitude test, with h^-3 scaling.
    doc["scene"]["light_source"]["radius"] = .15
    doc["crystal"][0]["shape"]["height"] = 3e15
    ball = _run(doc, tmp_path / "faint_ball.json", backend, 617)
    assert ball.emitted_energy == 65536
    y = ball.flt_buf[:, :, 1].sum(dtype=float)
    assert y * 2e6 / 65536 == pytest.approx(7.416e-19 * (1e8 / 3e15)**3, rel=.08, abs=0)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_tall_column_basal_latitude(backend, tmp_path):
    """A narrow latitude band can also fall between absolute angle samples."""
    n = 65536
    doc = _level_column(n)
    doc["crystal"][0]["shape"]["height"] = 1e8
    doc["filter"][0].update(raypath=[1, 2], symmetry="")
    # In the narrow limit, the integral of overlap over all translations
    # is the squared hexagon area. Multiply by (n_ice/h)^2 and the angular
    # density at alignment, including the sphere chord for a volume lamp.
    for zenith, radius, expected in (
        (90, .15, 7.416e-19),
        (dict(type="gauss", mean=90, std=1), 0, 1.695e-19),
        (dict(type="gauss_legacy", mean=90, std=1), 0, 1.695e-19),
    ):
        doc["crystal"][0]["axis"]["zenith"] = zenith
        doc["scene"]["light_source"]["radius"] = radius
        result = _run(doc, tmp_path / "latitude.json", backend, 617)
        assert result.emitted_energy == n
        y = result.flt_buf[:, :, 1].sum(dtype=float)
        assert y * 2e6 / n == pytest.approx(expected, rel=.08, abs=0)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_straight_column_height(backend, tmp_path):
    """36 PD still contributes when directed side-entry sampling is unavailable."""
    n = 262147
    doc = _level_column(n)
    doc["crystal"][0]["shape"]["height"] = .04
    doc["filter"][0]["raypath"] = [3, 6]
    result = _run(doc, tmp_path / "straight.json", backend, 617)
    assert result.emitted_energy == n
    assert any("lamp transmission mask=252" in line for line in result.log_lines)
    # Integrate the projected overlap of translated rectangles over axis
    # azimuth and roll. Only a narrow azimuth band survives at height .04.
    y = result.flt_buf[:, :, 1]
    assert y[180, 360] * 2e6 / n == pytest.approx(34.300, rel=.12)
    assert np.count_nonzero(y) == 1
    assert result.snapshot_intensity * .08 * y.size == pytest.approx(y.sum(), rel=1e-4)
    assert result.anchor_l99_sky == pytest.approx(y.sum() * 2048, rel=1e-4)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_equatorial_column_aperture(backend, tmp_path):
    """Independent axis-azimuth quadrature, scaled to two million incident rays."""
    n = 262147
    doc = _level_column(n)
    result = _run(doc, tmp_path / "column.json", backend, 567)
    assert result.emitted_energy == n
    y = result.flt_buf[:, :, 1] * (2e6 / n)
    assert y.sum() == pytest.approx(1994.484, rel=.015)
    assert result.snapshot_intensity * .08 * y.size == pytest.approx(y.sum() * n / 2e6, rel=1e-4)
    assert y[180].sum() == pytest.approx(y.sum())
    # Separate the two sides of the lamp. A spike with the right total
    # or a wrong Snell radical above the critical angle fails these bins.
    sectors = y[180].reshape(12, 60).sum(axis=1)
    half = np.array([875.339, 566.860, 369.555, 161.930, 18.907, 1.893]) / 2
    np.testing.assert_allclose(sectors, np.r_[half[::-1], half], rtol=.17, atol=.4)
    assert np.count_nonzero(y[180]) >= 700
    assert result.anchor_l99_sky > 0

    doc["scene"]["light_source"].update(range=8, extinction=.02, z_min=-1, z_max=1)
    clipped = _run(doc, tmp_path / "finite.json", backend, 8191)
    assert clipped.emitted_energy == n
    assert clipped.flt_buf[:, :, 1].sum() * 2e6 / n == pytest.approx(368.322, rel=.05)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_equatorial_column_height(backend, tmp_path):
    """Independent basal and side integrals above the directed sampling window."""
    n = 65536
    doc = _level_column(n)
    doc["crystal"][0]["shape"]["height"] = 5.1
    for path, symmetry, expected in (([1], "", 145.338), ([3, 1, 6], "PD", 516.571)):
        doc["filter"][0].update(raypath=path, symmetry=symmetry)
        result = _run(doc, tmp_path / "height.json", backend, 617)
        assert result.emitted_energy == n
        y = result.flt_buf[:, :, 1] * (2e6 / n)
        assert y.sum() == pytest.approx(expected, rel=.05)
        assert y[180].sum() == pytest.approx(y.sum())


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_equatorial_column_hit_budget(backend, tmp_path):
    n = 131075
    doc = _level_column(n)
    for hits, path, expected in ((1, [1], 561.164), (2, [3, 1, 6], 0),
                                 (3, [1, 2, 1], 119.612), (4, [2, 1, 2], 119.612)):
        doc["scene"]["max_hits"] = hits
        doc["filter"][0].update(raypath=path, symmetry="")
        result = _run(doc, tmp_path / "hits.json", backend, 9137)
        assert result.emitted_energy == n
        assert result.flt_buf[:, :, 1].sum() * 2e6 / n == pytest.approx(expected, rel=.035)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_equatorial_column_anchor(backend, tmp_path):
    """Rebuild the published anchor from an independent full-size view."""
    doc = _level_column(262147)
    doc["scene"]["light_source"]["spectrum"] = "D65"
    doc["filter"][0]["symmetry"] = "PBD"
    render = doc["render"][0]
    render.update(resolution=[2048, 1024], ev_mode="relative", overlap=0)
    render["lens"]["type"] = "dual_fisheye_equal_area"
    result = _run(doc, tmp_path / "anchor.json", backend, 93563)
    xyz = result.flt_buf
    np.testing.assert_allclose(xyz.sum(axis=(0, 1)) * 2e6 / result.emitted_energy,
                               [1130, 1190, 1330], rtol=.09)
    coarse = xyz[:, :, 1].reshape(128, 8, 256, 8).sum(axis=(1, 3))
    positive = coarse[coarse > 0]
    # Independent type-7 oracle for the shared interpolated sky percentile.
    expected = np.quantile(positive, .99, method="linear") / 64 * (512**2 / 2)
    assert result.anchor_l99_sky == pytest.approx(expected, rel=2e-4)
    assert result.rgb_buf.any()


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_equatorial_column_residual(backend, tmp_path):
    """Straight, equatorial and ordinary contributions coexist in one committed batch."""
    n = 262147
    doc = _level_column(n)
    doc["filter"] = []
    del doc["scene"]["scattering"][0]["entries"][0]["filter"]
    result = _run(doc, tmp_path / "unfiltered.json", backend, 73531)
    assert result.emitted_energy == n
    assert any("lamp transmission mask=16777215" in line for line in result.log_lines)
    y = result.flt_buf[:, :, 1] * (2e6 / n)
    assert y[180, 360] > 4000  # straight
    assert np.count_nonzero(y[180]) > 400  # equatorial
    assert y[:179].sum() + y[181:].sum() > 1000  # ordinary
    assert result.snapshot_intensity * .08 * y.size == pytest.approx(y.sum() * n / 2e6, rel=.002)

    doc["filter"] = [dict(id=1, type="entry_exit", entry=3, exit=6, min_len=2, max_len=4)]
    doc["scene"]["scattering"][0]["entries"][0]["filter"] = 1
    mixed = _run(doc, tmp_path / "mixed.json", backend, 73531)
    assert mixed.emitted_energy == n
    assert any("lamp transmission mask=12292" in line for line in mixed.log_lines)


@lru_cache(maxsize=None)
def _parallel_side_y(altitude=15, height=.35, steps=32768, wavelength=555):
    """FP64 midpoint quadrature of six physical entrance rectangles at 555 nm.

    Snell's tangential components translate the opposite rectangle back onto
    the entrance plane. Integrate its intersection, projected incidence and
    the two reciprocal Fresnel transmissions over a full free rotation. The
    intercepted-ray law divides by half the complete prism surface area.
    The point source is at 20 m; its entire segment has extinction .001/m.
    No production aperture, mask, planner, random draws or backend is used.
    """
    phi = (np.arange(steps) + .5) * (2 * np.pi / steps)
    el = np.deg2rad(altitude)
    mu = np.cos(el) * np.cos(phi)
    visible = mu > 0
    mu = mu[visible]
    # Ice Sellmeier equation, wavelength in micrometres.
    l2 = (wavelength / 1000)**2
    n = np.sqrt(1 + .701777 / (1 - .008844 / l2) + 1.091144 / (1 - 79.695 / l2))
    tangent = np.cos(el) * np.sin(phi[visible]) / n
    axial = np.sin(el) / n
    normal = np.sqrt(1 - tangent**2 - axial**2)
    travel = (np.sqrt(3) / 2) / normal
    overlap = np.maximum(0, .5 - abs(tangent) * travel) * np.maximum(0, height - abs(axial) * travel)
    rs = ((mu - n * normal) / (mu + n * normal))**2
    rp = ((n * mu - normal) / (n * mu + normal))**2
    transmission = (1 - (rs + rp) / 2)**2
    surface = 3 * height + 3 * np.sqrt(3) / 4
    return 2 * 6 / surface * np.sum(overlap * mu * transmission) / steps * np.exp(-.001 * 20) / 20


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_filtered_parallel_energy_oracle(backend, tmp_path):
    n = 32771  # Short tail must not add independent attempts to the root denominator.
    doc = _horizontal_plate(n)
    doc["scene"]["light_source"]["radius"] = 0
    expected = _parallel_side_y()
    assert expected == pytest.approx(_parallel_side_y(steps=65536), rel=1e-7)
    assert expected * 2e6 == pytest.approx(4529.063, rel=1e-5)

    def measure(filters, hits=4, selected=1, seed=1847):
        doc["filter"] = filters
        doc["scene"]["max_hits"] = hits
        doc["scene"]["scattering"][0]["entries"][0]["filter"] = selected
        result = _run(doc, tmp_path / "filter.json", backend, seed)
        assert result.emitted_energy == n
        y = result.flt_buf[:, :, 1].sum(dtype=float)
        assert result.snapshot_intensity * .08 * 720 * 360 == pytest.approx(y, rel=2e-4, abs=1e-30)
        print(f"energy backend={backend} hits={hits} filters={filters} Y/root={y/n:.12g} expected={expected:.12g}")
        return result, y / n

    # CTest owns the hit-budget and filter-grammar permutations. Keep the
    # full C-API projection/anchor ledger and one overlapping Boolean union.
    straight = dict(id=1, type="raypath", raypath=[3, 6], symmetry="PD")
    ends = dict(id=2, type="entry_exit", entry=3, exit=6, min_len=2, max_len=2, symmetry="PD")
    compound = dict(id=3, type="complex", composition=[[1], [1, 2], [2]], symmetry="PD")
    for filters, selected in (([straight], 1), ([straight, ends, compound], 3)):
        result, y = measure(filters, hits=64, selected=selected)
        assert y == pytest.approx(expected, rel=.006)
        assert result.anchor_l99_sky == pytest.approx(y * n * 2048, rel=2e-4)
        assert not any("lamp single exit" in line for line in result.log_lines)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_lamp_long_residual_conservation(backend, tmp_path):
    """A length partition conserves full energy, including the high-budget tail."""
    n = 8195
    doc = _mixture_scene(n, [(1, 3, 1), (2, 7, 1)])
    doc["scene"]["max_hits"] = 64
    doc["scene"]["light_source"]["radius"] = 0
    partitions = [[], [dict(id=1, type="entry_exit", min_len=1, max_len=3)],
                  [dict(id=1, type="entry_exit", min_len=4, max_len=64)]]
    samples = [[], [], []]
    for seed in _SEEDS:
        for i, filters in enumerate(partitions):
            doc["filter"] = filters
            for entry in doc["scene"]["scattering"][0]["entries"]:
                if filters:
                    entry["filter"] = 1
                else:
                    entry.pop("filter", None)
            result = _run(doc, tmp_path / "residual.json", backend, seed)
            assert result.emitted_energy == n
            y = result.flt_buf[:, :, 1].sum(dtype=float)
            assert result.snapshot_intensity * .08 * 720 * 360 == pytest.approx(y, rel=.002)
            assert result.anchor_l99_sky > 0
            assert not any("lamp single exit" in line for line in result.log_lines)
            samples[i].append(y / n)
            print(f"residual backend={backend} seed={seed} partition={i} Y/root={y/n:.12g}")
    samples = np.asarray(samples)
    assert samples[2].min() > 0  # paths beyond the integral's three-hit ownership survive
    # Correlated draws are not independent trials. Bound the paired partition
    # discrepancy using replicas, rather than adding their correlated variances.
    discrepancy = samples[0] - samples[1] - samples[2]
    se = discrepancy.std(ddof=1) / np.sqrt(len(_SEEDS))
    assert abs(discrepancy.mean()) <= 5 * se + .005 * samples[0].mean()


@lru_cache(maxsize=None)
def _horizontal_column_side_y(steps=1024, wavelength=555):
    # Independent orientation quadrature: a horizontal axis has dot product
    # cos(lamp elevation)*cos(axis bearing) with the incident direction. The
    # rectangular entrance/exit overlap then depends on this axial component.
    bearings = (np.arange(steps) + .5) * (2 * np.pi / steps)
    axial = np.cos(np.deg2rad(15)) * np.cos(bearings)
    return np.mean([_parallel_side_y(np.rad2deg(np.arcsin(z)), height=2, steps=4096, wavelength=wavelength) for z in axial])


def _mixture_scene(n, entries):
    doc = _horizontal_plate(n)
    column = copy.deepcopy(doc["crystal"][0])
    column["id"] = 2
    column["shape"]["height"] = 2
    column["axis"]["zenith"] = 90
    doc["crystal"].append(column)
    doc["scene"]["light_source"]["radius"] = 0
    doc["scene"]["ray_allocation"] = "proportional"
    doc["scene"]["max_hits"] = 64
    doc["filter"] = [
        dict(id=1, type="raypath", raypath=[3, 6], symmetry="PD"),
        dict(id=2, type="entry_exit", entry=3, exit=6, min_len=2, max_len=2, symmetry=""),
        dict(id=3, type="complex", composition=[[1], [1, 4], [4]], symmetry="PD"),
        dict(id=4, type="entry_exit", entry=3, exit=6, min_len=2, max_len=2, symmetry="PD"),
        dict(id=5, type="raypath", raypath=[3, 3], symmetry="PD"),
    ]
    doc["scene"]["scattering"][0]["entries"] = [
        dict(crystal=crystal, proportion=share, filter=selected) for crystal, share, selected in entries
    ]
    return doc


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_lamp_mixture_independent_energy(backend, tmp_path):
    """The oracle is a physical entrance-area integral, not another backend."""
    n = 65539
    entries = [(1, 3, 3), (2, 7, 2)]
    physical = {1: _parallel_side_y(), 2: _horizontal_column_side_y()}
    fractions = {2: 1/6, 3: 1}
    total_share = sum(p for _, p, _ in entries)
    expected = sum(p * physical[c] * fractions[f] for c, p, f in entries) / total_share
    doc = _mixture_scene(n, entries)
    result = _run(doc, tmp_path / "mixture.json", backend, 1847)
    y = result.flt_buf[:, :, 1].sum(dtype=float)
    print(f"mixture backend={backend} entries={entries} Y/root={y/n:.12g} expected={expected:.12g}")
    assert result.emitted_energy == n
    assert y/n == pytest.approx(expected, rel=.025)
    assert result.snapshot_intensity * .08 * 720 * 360 == pytest.approx(y, rel=2e-4)
    assert result.anchor_l99_sky == pytest.approx(y * 2048, rel=2e-4)
    assert not any("lamp single exit" in line for line in result.log_lines)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_lamp_mixture_remainder_resets_on_scene_change(backend, tmp_path, monkeypatch):
    monkeypatch.setenv("LUMICE_DISPATCH_RAY_NUM", "8192")
    paths = []
    for i, share in enumerate((65538, 65537)):
        # Each scene independently rounds the bright share down to zero.
        # Leaking the first scene's remainder would deal the second one a root.
        doc = _mixture_scene(32768, [(1, share, 5), (2, 1, 2)])
        doc["crystal"][1]["axis"]["zenith"] = 0
        path = tmp_path / f"scene-{i}.json"
        path.write_text(json.dumps(doc))
        paths.append(str(path))
    result = run_scene_sequence_capi_buffered(paths, backend=backend, sim_seed=1847,
                                             num_workers=1, preserve_dispatch_env=True)
    assert result.routed_backend == backend and not result.fell_back
    assert result.emitted_energy == 32768
    np.testing.assert_array_equal(result.flt_buf, 0)


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_lamp_mixture_spectral_energy(backend, tmp_path):
    # Two discrete lines independently check the refractive index, power and
    # CIE Y response. CIE Y(450)=.038, Y(650)=.107; these are input data,
    # not the engine's wavelength proposal or another rendered scene.
    n = 32768  # The configured budget is split evenly between the two lines.
    lines = [(450, .4, .038), (650, 1.6, .107)]
    expected = sum(weight * cie_y * (.3 * _parallel_side_y(wavelength=nm) +
                   .7 / 6 * _horizontal_column_side_y(wavelength=nm)) for nm, weight, cie_y in lines)
    doc = _mixture_scene(n, [(1, 3, 3), (2, 7, 2)])
    doc["scene"]["light_source"]["spectrum"] = [dict(wavelength=nm, weight=w) for nm, w, _ in lines]
    result = _run(doc, tmp_path / "spectrum.json", backend, 1847)
    y = result.flt_buf[:, :, 1].sum(dtype=float)
    assert result.emitted_energy == n
    assert y/(n/2) == pytest.approx(expected, rel=.025)
    print(f"spectrum mixture backend={backend} Y/line-root={y/(n/2):.12g} expected={expected:.12g}")


@pytest.mark.slow
@pytest.mark.skipif(not _AVAILABLE, reason="requires Metal or CUDA")
def test_lamp_mixture_drain_windows(tmp_path, monkeypatch):
    monkeypatch.setenv("LUMICE_DISPATCH_RAY_NUM", "8192")
    doc = _mixture_scene(65539, [(1, 3, 3), (2, 7, 2)])
    windows = []
    for batches in (64, 1):
        monkeypatch.setenv("LUMICE_XYZ_DRAIN_BATCHES", str(batches))
        result = _run(doc, tmp_path / "drains.json", _GPU, 1847)
        windows.append(result)
        assert result.emitted_energy == 65539
    # The same draws cross different drain boundaries: a deterministic
    # accumulation identity, unlike independently rendered MC estimates.
    np.testing.assert_allclose(windows[0].flt_buf, windows[1].flt_buf, rtol=1e-6, atol=0)
    assert windows[0].anchor_l99_sky == pytest.approx(windows[1].anchor_l99_sky, rel=1e-6)
    assert windows[0].snapshot_intensity == pytest.approx(windows[1].snapshot_intensity, rel=1e-6)


@lru_cache(maxsize=None)
def _general_prism_side_y(steps=256):
    """Independent rectangle overlap quadrature over isotropic orientations."""
    phi = (np.arange(4 * steps) + .5) * (2 * np.pi / (4 * steps))
    z, weights = np.polynomial.legendre.leggauss(steps)
    axial = z[:, None]
    x = np.sqrt(1 - axial**2) * np.cos(phi)
    y = np.sqrt(1 - axial**2) * np.sin(phi)
    weights = weights[:, None] / 2
    l2 = .555**2
    n = np.sqrt(1 + .701777 / (1 - .008844 / l2) + 1.091144 / (1 - 79.695 / l2))
    area = 0
    for phase in np.arange(6) * np.pi / 3:
        mu = np.maximum(0, x * np.cos(phase) + y * np.sin(phase))
        tangent = -x * np.sin(phase) + y * np.cos(phase)
        depth = np.sqrt(n*n - 1 + mu*mu)
        travel = np.sqrt(3) / (2 * depth)
        overlap = np.maximum(0, .5 - abs(tangent) * travel) * np.maximum(0, 2 - abs(axial) * travel)
        rs = ((mu - depth) / (mu + depth))**2
        rp = ((n*n * mu - depth) / (n*n * mu + depth))**2
        area += np.sum(weights * overlap * mu * (1 - (rs + rp) / 2)**2) / len(phi)
    return area / (1.5 * (np.sqrt(3) / 4 + 2)) * np.exp(-.02) / 20


@pytest.mark.slow
@pytest.mark.parametrize("backend", _ORACLE_BACKENDS)
def test_general_parallel_energy_partition(backend, tmp_path):
    """Isotropic direct Y and the direct/residual union, in full and near-lamp views."""
    n = 131072
    doc = _horizontal_plate(n)
    doc["scene"]["light_source"].update(radius=0, range=0, z_min=-100)
    doc["scene"]["max_hits"] = 4
    doc["crystal"][0]["shape"]["height"] = 2
    doc["crystal"][0]["axis"]["zenith"] = {"type": "uniform", "mean": 0, "std": 360}
    doc["filter"] = [dict(id=3, type="raypath", raypath=[3, 6], symmetry="PBD")]
    entry = doc["scene"]["scattering"][0]["entries"][0]
    entry["filter"] = 3
    direct, residual, total = [], [], []

    def energy(result):
        y = result.flt_buf[:, :, 1]
        return np.array([y.sum(dtype=float), y[149:152, 359:362].sum(dtype=float)]) / n
    for seed in _SEEDS:
        doc["filter"][-1]["action"] = "filter_in"
        a = _run(doc, tmp_path / "direct.json", backend, seed)
        y = a.flt_buf[:, :, 1].sum(dtype=float) / n
        near = a.flt_buf[149:152, 359:362, 1].sum(dtype=float) / n
        assert y > 0 and near == pytest.approx(y, rel=2e-5)
        direct.append(y)
        doc["filter"][-1]["action"] = "filter_out"
        b = _run(doc, tmp_path / "residual.json", backend, seed)
        entry.pop("filter")
        c = _run(doc, tmp_path / "all.json", backend, seed)
        entry["filter"] = 3
        residual.append(energy(b))
        total.append(energy(c))
    direct, residual, total = np.array(direct), np.array(residual), np.array(total)
    difference = total - residual - direct[:, None]
    # Filters change the trace RNG stream and the independent integral's sample
    # count. Bound uncertainty by the marginal standard deviations, allowing any
    # same-seed covariance; three paired discrepancies can understate tail noise.
    uncertainty = (total.std(axis=0, ddof=1) + residual.std(axis=0, ddof=1) + direct.std(ddof=1)) / np.sqrt(len(_SEEDS))
    print(f"general parallel backend={backend} direct={direct} union residual={difference}")
    assert np.all(abs(difference.mean(axis=0)) <= 5 * uncertainty + .005 * direct.mean())
    expected = _general_prism_side_y()
    assert expected == pytest.approx(_general_prism_side_y(512), rel=1e-4)
    assert abs(direct.mean() - expected) <= 5 * direct.std(ddof=1) / np.sqrt(len(_SEEDS)) + .005 * expected
