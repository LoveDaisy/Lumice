"""Isolate one-time macOS Metal pipeline warm-up into a single session fixture.

Under pytest-xdist (`-n 3`), whichever Metal test happens to run first on a
fresh worker absorbs ~25s of one-time Metal device and shader pipeline
initialization. Charging that warm-up to a random test causes recurring false
reds against the 30s unregistered-test ceiling whenever scheduling shifts.
`duration_report_plugin.py` accounts session-scoped fixtures under their own
fixture id (`test/parity-cross-backend::<fixture:_metal_session_warmup>`),
keeping every individual parity test's reported duration at its true warm cost.
"""

from __future__ import annotations

import json
import platform

import pytest


@pytest.fixture(scope="session", autouse=True)
def _metal_session_warmup(request, tmp_path_factory):
    if platform.system() != "Darwin":
        return
    if not any(item.get_closest_marker("slow") for item in request.session.items):
        return

    from test.e2e._config_overrides import write_config_with_ray_num
    from test.e2e._divergent_cases import lamp_scene
    from test.e2e.capi_runner import run_scene_capi_buffered
    from test.e2e.runner import get_project_root

    tmp_dir = tmp_path_factory.mktemp("metal_warmup")
    sun_cfg = write_config_with_ray_num(
        get_project_root() / "test" / "e2e" / "configs" / "cpu_backend_route.json",
        tmp_dir / "sun_warmup.json",
        1024,
    )
    run_scene_capi_buffered(str(sun_cfg), sim_seed=42, backend="metal", timeout_sec=120)

    lamp_cfg = tmp_dir / "lamp_warmup.json"
    lamp_cfg.write_text(json.dumps(lamp_scene("plate", ray_num=1024)), encoding="utf-8")
    run_scene_capi_buffered(str(lamp_cfg), sim_seed=42, backend="metal", timeout_sec=120)
