"""Isolate one-time macOS Metal pipeline warm-up into a single session fixture.

Under pytest-xdist (`-n 3`), whichever Metal test happens to run first on a
fresh worker absorbs ~25-35s of one-time Metal device and shader pipeline
initialization. Charging that warm-up to a random test causes recurring false
reds against the 30s unregistered-test ceiling or per-test drain timeouts
whenever scheduling shifts. `duration_report_plugin.py` accounts session-scoped
fixtures under their own fixture id (`test::<fixture:_metal_session_warmup>`),
keeping every individual test's reported duration at its true warm cost.
"""

from __future__ import annotations

import json
import os
import platform
from pathlib import Path

import pytest

_PERF_DIR = (Path(__file__).resolve().parent / "performance").resolve()


def _is_under_performance(item: pytest.Item) -> bool:
    try:
        Path(str(item.path)).resolve().relative_to(_PERF_DIR)
        return True
    except ValueError:
        return False


@pytest.fixture(scope="session", autouse=True)
def _metal_session_warmup(request, tmp_path_factory):
    if platform.system() != "Darwin":
        return
    if os.environ.get("LUMICE_SKIP_METAL_TESTS") == "1":
        return
    slow_items = [item for item in request.session.items if item.get_closest_marker("slow")]
    if not slow_items:
        return
    # Throughput gates under test/performance/ spawn CLI subprocesses rather
    # than using the in-process C API library; warming up in-process Metal here
    # would burn ~25s for no benefit.
    if all(_is_under_performance(item) for item in slow_items):
        return

    from test.e2e._config_overrides import write_config_with_ray_num
    from test.e2e._divergent_cases import lamp_scene
    from test.e2e.capi_runner import run_scene_capi_buffered
    from test.e2e.runner import get_project_root

    tmp_dir = tmp_path_factory.mktemp("metal_warmup")
    sun_cfg = write_config_with_ray_num(
        get_project_root() / "test" / "e2e" / "configs" / "cpu_backend_route.json",
        tmp_dir,
        1024,
    )
    run_scene_capi_buffered(str(sun_cfg), sim_seed=42, backend="metal", timeout_sec=120)

    lamp_cfg = tmp_dir / "lamp_warmup.json"
    lamp_cfg.write_text(json.dumps(lamp_scene("plate", ray_num=1024)), encoding="utf-8")
    run_scene_capi_buffered(str(lamp_cfg), sim_seed=42, backend="metal", timeout_sec=120)
