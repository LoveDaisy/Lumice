"""Offline MC hooks through the shared library, including real server RGB parity."""

import json
from pathlib import Path

import numpy as np
import pytest

from scripts.mc_angular_oracle import APOTHEM, audit_prism35_support, support_scan
from test.e2e.capi_runner import _load_lib, run_scene_capi_buffered
from test.support.mc_verification import VerificationApi

pytestmark = pytest.mark.slow


@pytest.fixture(scope="module")
def api():
    return VerificationApi(_load_lib())


def test_display_matches_server_bytes(api, tmp_path):
    root = Path(__file__).resolve().parents[2]
    config = json.loads((root / "test/e2e/configs/bench_light_single_ms.json").read_text())
    config["scene"]["ray_num"] = 20000
    config["scene"]["light_source"]["spectrum"] = [
        {"wavelength": wl, "weight": 1} for wl in (450, 550, 650)]
    render = config["render"][0]
    render.update(resolution=[128, 64], lens={"type": "rectangular", "fov": 180},
                  intensity_factor=4, overlap=0)
    path = tmp_path / "display.json"
    path.write_text(json.dumps(config))
    frame = run_scene_capi_buffered(str(path), sim_seed=725, backend="legacy")
    assert frame.has_valid_data and frame.emitted_energy > 0
    assert frame.emitted_energy.is_integer() and frame.emitted_energy < 2**24
    assert np.count_nonzero(frame.rgb_buf) > 100
    # Absolute exposure's float32 numerator; emitted energy is integral here.
    gain = np.float32(np.float32(4) * np.float32(.08) * np.float32(128*64)) / frame.emitted_energy
    actual = api.display(frame.flt_buf, gain)
    np.testing.assert_array_equal(actual, frame.rgb_buf)


def test_anchor_uses_product_layout_and_radiance(api):
    plane = np.full(api.anchor_shape, 2.0, dtype=np.float64)
    # Dual equal-area discs: pixel solid angle = 2/radius^2.
    radius = min(plane.shape[1] // 2, plane.shape[0]) / 2
    assert api.anchor(plane) == 2 / (2 / radius**2)
    assert api.anchor(np.zeros_like(plane)) == 0
    with pytest.raises(ValueError):
        api.anchor(plane[:-1])
    plane[0, 0] = np.nan
    with pytest.raises(ValueError):
        api.anchor(plane)


def test_corridor_support_counterexample_is_reported(api):
    report = support_scan(api)
    assert report["support_loss_detected"]
    assert not report["exact_support_proven"]
    for witness in report["witnesses"]:
        assert witness["transmission"] > 0
        assert witness["t"] > witness["t_hi"]
        assert witness["hit"] == 2
        z, t = witness["z"], witness["t"]
        x = -np.sqrt(1-z*z-t*t)
        audit = audit_prism35_support(api, [[x, t, z]], [[APOTHEM, witness["y"], witness["h"]]])
        assert audit["accepted"] == 1 and audit["outside_t"] == 1
        assert audit["support_loss_detected"]


def test_height_draw_pays_both_mixture_branches(api):
    z = np.linspace(-.5, .5, 4096)
    t, y = np.full(len(z), .3), np.full(len(z), .1)
    ranges = api.prism35_ranges(1.31, .35, z, t, y)
    width = ranges[:, 5]-ranges[:, 4]
    inside = (ranges[:, 6] >= ranges[:, 4]) & (ranges[:, 6] <= ranges[:, 5])
    density = np.full(len(z), 1/.35)
    good = width > 1e-4
    density[good] = 1/(32*.35) + inside[good]*(31/32)/width[good]
    np.testing.assert_allclose(ranges[:, 7]*density, 1, rtol=2e-6)
    np.testing.assert_array_equal(ranges, api.prism35_ranges(1.31, .35, z, t, y))
    with pytest.raises(ValueError):
        api.prism35_ranges(1.31, .35, [2], [0], [0])


def test_display_preserves_shape_and_rejects_nonfinite(api):
    rgb = api.display(np.zeros((2, 7, 3), dtype=np.float64))
    assert rgb.dtype == np.uint8 and rgb.shape == (2, 7, 3)
    assert not rgb.any()
    with pytest.raises(ValueError):
        api.display([[np.nan, 0, 0]])
    with pytest.raises(ValueError):
        api.display([[1, 1, 1]], -1)
