"""Binding D1 gate: sustained Metal >= real legacy multi-worker CPU.

Two heavy multi-scattering, multi-crystal filtered scenes retain their committed
physics and render settings. Metal uses its infinite-budget twin for ten
whole drain windows; CPU retains the committed finite fixture. Five fixed
interleaved pairs report all rows, dispersion and the ratio of medians; no retries, trimming or xfails.
Routing and valid-rate guards plus the bounded subprocess catch fallback,
invalid instrumentation, catastrophic slowdown and hangs directly. CPU gains
may cross D1 parity, but cannot independently masquerade as a Metal disaster
at the retired C2 1.5x moving-denominator proxy.

Darwin-only; requires the release CLI. See doc/testing/performance-testing.md.
"""

import platform

import pytest

from test.e2e._metal_throughput import run_heavy_gate
from test.e2e.runner import get_project_root

pytestmark = pytest.mark.skipif(
    platform.system() != "Darwin", reason="Metal backend is only available on macOS"
)

_CONFIGS_DIR = get_project_root() / "test" / "e2e" / "configs"
_HEAVY_CONFIGS = ["ms_multi_crystal_complex_filter", "ms_multi_crystal_filtered_bd"]
_TIMEOUT = 240


@pytest.mark.slow
@pytest.mark.parametrize("config_name", _HEAVY_CONFIGS)
def test_metal_throughput_gate(config_name, tmp_path):
    run_heavy_gate(_CONFIGS_DIR / f"{config_name}.json", tmp_path, _TIMEOUT)
