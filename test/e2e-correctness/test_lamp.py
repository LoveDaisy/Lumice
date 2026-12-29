"""Lamp product-boundary smoke; numerical backend equivalence lives in parity."""

import copy
import json
import os
import platform
import subprocess
import sys

import numpy as np
import pytest
from PIL import Image

from test.e2e._divergent_cases import lamp_scene
from test.e2e.runner import get_project_root, run_lumice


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
@pytest.mark.skipif(platform.system() != "Darwin" or os.environ.get("LUMICE_SKIP_METAL_TESTS") == "1",
                    reason="requires Metal")
def test_metal_builds_single_exit_only_on_demand(tmp_path):
    # One fresh Python process isolates the process-wide lazy single_exit_pso
    # static while paying only a single Metal device warm-up instead of three.
    # Ordering Sun -> Filtered -> Ordinary(2 batches) checks that Sun and
    # filtered runs never trigger construction, while the ordinary lamp builds
    # the single-exit pipeline once and reuses it across both batches.
    batch_size = 512

    sun_doc = lamp_scene("plate", ray_num=2 * batch_size)
    sun_doc["scene"]["light_source"] = {"type": "sun", "altitude": 20, "azimuth": 0,
                                        "diameter": 0.5, "spectrum": "D65"}
    sun_cfg = tmp_path / "sun.json"
    sun_cfg.write_text(json.dumps(sun_doc), encoding="utf-8")

    filtered_doc = lamp_scene("plate", ray_num=2 * batch_size)
    filtered_doc["scene"]["light_source"]["spectrum"] = "D65"
    filtered_doc["filter"] = [{"id": 1, "type": "raypath", "raypath": [1, 3],
                               "symmetry": "PBD", "action": "filter_in"}]
    filtered_doc["scene"]["scattering"][0]["entries"][0]["filter"] = 1
    filtered_cfg = tmp_path / "filtered.json"
    filtered_cfg.write_text(json.dumps(filtered_doc), encoding="utf-8")

    ordinary_doc = lamp_scene("plate", ray_num=2 * batch_size)
    ordinary_doc["scene"]["light_source"]["spectrum"] = "D65"
    ordinary_cfg = tmp_path / "ordinary.json"
    ordinary_cfg.write_text(json.dumps(ordinary_doc), encoding="utf-8")

    probe = (
        "import json, sys\n"
        "from test.e2e.capi_runner import LUMICE_LOG_VERBOSE, run_scene_capi_buffered\n"
        "out = {}\n"
        "for name, path in zip(('sun', 'filtered', 'ordinary'), sys.argv[1:]):\n"
        "    r = run_scene_capi_buffered(path, sim_seed=42, backend='metal', timeout_sec=120, log_level=LUMICE_LOG_VERBOSE)\n"
        "    assert r.routed_backend == 'metal' and not r.fell_back, (name, r.routed_backend, r.fell_back)\n"
        "    out[name] = '\\n'.join(r.log_lines)\n"
        "print('PROBE_JSON ' + json.dumps(out))\n"
    )
    root = get_project_root()
    env = dict(os.environ)
    env["LUMICE_DISPATCH_RAY_NUM"] = str(batch_size)
    env["PYTHONPATH"] = str(root) + os.pathsep + env.get("PYTHONPATH", "")
    proc = subprocess.run(
        [sys.executable, "-c", probe, str(sun_cfg), str(filtered_cfg), str(ordinary_cfg)],
        cwd=root, env=env, capture_output=True, text=True, timeout=180,
    )
    assert proc.returncode == 0, f"probe failed ({proc.returncode}):\n{proc.stdout}\n{proc.stderr}"
    payload = [ln for ln in proc.stdout.splitlines() if ln.startswith("PROBE_JSON ")]
    assert payload, f"missing PROBE_JSON in output:\n{proc.stdout}\n{proc.stderr}"
    logs = json.loads(payload[-1][len("PROBE_JSON "):])

    build = "MetalTraceBackend: building single-exit pipeline"
    dispatch = "Metal lamp single exit"
    assert build not in logs["sun"] and dispatch not in logs["sun"], logs["sun"]
    assert build not in logs["filtered"] and dispatch not in logs["filtered"], logs["filtered"]
    assert logs["ordinary"].count(build) == 1 and logs["ordinary"].count(dispatch) > 1, logs["ordinary"]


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


@pytest.mark.slow
def test_directed_lamp_records_unreduced_members_across_cpu_sessions(tmp_path):
    from test.e2e import capi_runner as cr

    doc = lamp_scene("column", ray_num=32768)
    doc["crystal"][0]["shape"]["height"] = 1
    doc["crystal"][0]["axis"]["zenith"]["std"] = 1
    doc["scene"]["light_source"].update(
        altitude=12, azimuth=0, distance=20, radius=.15, extinction=.001, z_min=-1.6, spectrum="D65")
    doc["filter"] = [{"id": 1, "type": "raypath", "raypath": [3, 1, 5, 8, 2],
                      "symmetry": "PBD", "action": "filter_in"}]
    doc["scene"]["scattering"][0]["entries"][0]["filter"] = 1
    config = tmp_path / "column.json"
    config.write_text(json.dumps(doc))
    request = cr.LUMICE_RaypathAnalysisRequest()
    request.roi_mode = cr.LUMICE_RAYPATH_ROI_FULL_SKY
    request.infinite = cr.LUMICE_RAYPATH_RAY_BUDGET_SCENE_DEFAULT
    # Six side labels, two traversal senses, and both choices of first cap.
    expected = {(3 + i, cap, 3 + (i + step) % 6, 3 + (i + step + 3) % 6, 3 - cap)
                for i in range(6) for cap in (1, 2) for step in (-2, 2)}
    first, replay = cr.run_raypath_analysis_capi_sessions(
        str(config), request, sessions=2, sim_seed=9137, num_workers=1, chain_id_symmetry=0)
    assert first.entries == replay.entries
    assert first.sim_ray_num == replay.sim_ray_num == doc["scene"]["ray_num"]
    assert len(first.entries) == len(expected)
    assert all(len(e.chain) == 1 and e.chain[0][0] == 1 and e.energy > 0 for e in first.entries)
    assert {tuple(e.chain[0][1]) for e in first.entries} == expected
    assert first.other_count == first.truncated_chain_count == 0

    # The independent continuous D65 integral (lamp_31582_oracle.py with
    # uniform wavelengths) gives 9.83e-11. Allow MC noise at ~4k exits.
    rendered = cr.run_scene_capi_buffered(str(config), sim_seed=9137)
    assert rendered.routed_backend == "legacy" and not rendered.fell_back
    assert rendered.emitted_energy == pytest.approx(first.sim_ray_num * 87.95327, rel=1e-5)
    assert rendered.flt_buf[:, :, 1].sum() / rendered.emitted_energy == pytest.approx(
        9.83e-11, rel=.15, abs=0)

    doc["scene"]["max_hits"] = 4
    config.write_text(json.dumps(doc))
    short = cr.run_raypath_analysis_capi(str(config), request, num_workers=2, chain_id_symmetry=0)
    assert short.sim_ray_num == first.sim_ray_num
    assert not short.entries and short.other_count == 0
