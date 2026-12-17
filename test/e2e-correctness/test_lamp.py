"""Lamp product-boundary smoke; numerical backend equivalence lives in parity."""

import copy
import json
import platform

import numpy as np
import pytest
from PIL import Image

from test.e2e._divergent_cases import lamp_scene
from test.e2e.runner import run_lumice


def test_lamp_cli_writes_a_nonempty_image(tmp_path):
    config = tmp_path / "lamp.json"
    config.write_text(json.dumps(lamp_scene(ray_num=4096)))
    result = run_lumice(["-f", str(config), "-o", str(tmp_path), "--backend", "cpu"])
    assert result.returncode == 0, result.stdout + result.stderr
    images = list(tmp_path.glob("img_*.jpg"))
    assert len(images) == 1
    image = np.asarray(Image.open(images[0]))
    assert image.shape[:2] == (64, 128)
    assert image.max() > 0


def test_lamp_inactive_layer_and_probability_do_not_change_first_layer_output(tmp_path):
    doc = lamp_scene(ray_num=512)
    baseline = None
    for probability in (0, 0.5, 1):
        case = copy.deepcopy(doc)
        case["scene"]["scattering"][0]["prob"] = probability
        second = copy.deepcopy(case["crystal"][0])
        second["id"] = 2
        second["axis"]["azimuth"] = {"type": "uniform", "mean": 0, "std": 0}
        case["crystal"].append(second)
        case["scene"]["scattering"].append(
            {"prob": 0, "entries": [{"crystal": 2, "proportion": 100}]})
        config = tmp_path / "lamp.json"
        config.write_text(json.dumps(case))
        result = run_lumice(["-f", str(config), "-o", str(tmp_path),
                             "--backend", "cpu", "--seed", "123"])
        assert result.returncode == 0, result.stdout + result.stderr
        images = list(tmp_path.glob("img_*.jpg"))
        assert len(images) == 1
        image = images[0].read_bytes()
        images[0].unlink()  # The next comparison must use the next run, never a stale image.
        if baseline is None:
            baseline = image
        assert image == baseline
    case["scene"]["scattering"][0]["entries"][0]["crystal"] = 2
    config.write_text(json.dumps(case))
    result = run_lumice(["-f", str(config), "-o", str(tmp_path), "--backend", "cpu"])
    assert result.returncode != 0
    assert "Layer 1, Entry 1" in result.stdout + result.stderr


@pytest.mark.slow
def test_lamp_capi_analysis_keeps_chain_capture_with_gpu_preference(tmp_path):
    # MC discovery is a CPU session by contract, irrespective of render preference.
    # Check actual chains, not just a nonempty image from a GPU fallback render.
    from test.e2e import capi_runner as cr

    config = tmp_path / "lamp.json"
    doc = lamp_scene(ray_num=4096)
    doc["scene"]["scattering"][0]["prob"] = 1.0
    doc["scene"]["scattering"].append(copy.deepcopy(doc["scene"]["scattering"][0]))
    second = copy.deepcopy(doc["crystal"][0])
    second["id"] = 2
    second["axis"]["azimuth"] = {"type": "uniform", "mean": 0, "std": 0}
    doc["crystal"].append(second)
    doc["scene"]["scattering"][1]["entries"][0]["crystal"] = 2
    doc["filter"] = [{"id": 13, "type": "direction", "az": 0, "el": 20, "radii": 5}]
    doc["scene"]["scattering"][1]["entries"][0]["filter"] = 13
    doc["raypath_color"] = [{"color": [1, 0, 0], "match": [
        {"layer": 1, "crystal": 2, "type": "direction", "az": 0, "el": 20, "radii": 5}]}]
    config.write_text(json.dumps(doc))
    request = cr.LUMICE_RaypathAnalysisRequest()
    request.roi_mode = cr.LUMICE_RAYPATH_ROI_FULL_SKY
    request.infinite = cr.LUMICE_RAYPATH_RAY_BUDGET_SCENE_DEFAULT
    preference = cr.LUMICE_BACKEND_METAL if platform.system() == "Darwin" else cr.LUMICE_BACKEND_CUDA
    result = cr.run_raypath_analysis_capi(str(config), request, sim_seed=42, preferred_backend=preference)
    assert result.active_backend == cr.LUMICE_BACKEND_CPU
    assert result.sim_ray_num == 4096
    assert result.entries
    assert sum(entry.energy for entry in result.entries) > 0
    assert sum(entry.count for entry in result.entries) > 0
    assert all(len(entry.chain) == 1 and entry.chain[0][0] == 1 and entry.chain[0][1]
               for entry in result.entries)
