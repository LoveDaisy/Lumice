"""Per-renderer Metal-vs-legacy-CPU parity for multi-renderer sessions.

A Metal session serves every renderer of the config at once: the exit tail
projects each exit ray onto N device planes (one per renderer), accumulates N
landed-weight slots, and the host reads N planes back
(``MetalTraceBackend::Impl::AccumRendererPlanes``; ``doc/backends/seam-design.md`` §4.2).
Before that, ``Simulator::CanUseBackend`` refused any config with more than one
renderer and the whole session ran on the legacy CPU path — so every existing
parity file, which runs one renderer, was structurally blind to the N-plane
path. This file is its coverage. Legacy CPU is the oracle, as everywhere in
this layer; the checks themselves live in ``test/e2e/_multi_renderer_parity.py``
(shared with the CUDA mirror), this file owns the scenes and the bars.

Two scenes, chosen for what they reach rather than for symmetry:

  * ``multi_lens`` — 3 renderers (linear / fisheye_equal_area /
    dual_fisheye_equal_area, all 256²), single wavelength (550 nm), 10M rays in
    the config, run here at 1M (``_RAY_NUM``; the config keeps 10M for the CUDA
    mirror).
    A count strictly between 1 and the device cap (``kMaxRenderersDevice`` = 4),
    dense enough that the battery's 4×4 block ruler is informative, and the one
    scene here whose scalar ledger is a constant, so the two-ledger check runs
    at its tight bar.
  * ``multi_renderer_parity_dual`` — the user's two-renderer document
    (fisheye_equidistant + dual_fisheye_equal_area, D65, three crystals with
    raypath filters), at a quarter of its resolution (256² + 512×256) and 20M
    rays. Two planes of DIFFERENT sizes in one session, which ``multi_lens``
    does not have: a wrong per-renderer plane offset (``xyz_off`` / ``lane_off``
    prefix sums) only shows when the planes are not all the same size. The
    scene the throughput gate measures (``multi_renderer_throughput_dual``, 5M
    rays at full resolution) is the same document, and at that size it is
    noise: legacy's own two-seed block-mean corr is 0.007 / 0.026, i.e. the
    battery's ruler cannot tell the oracle from itself, so nothing can be said
    with it. The quarter-resolution, 20M-ray derivative is where a statement
    becomes possible, and it is a separate fixture so the throughput numbers
    keep the document they were measured on.
    Its energy bar is the projection battery's ``T_ENERGY_TOL`` (``[1 +/- 0.05]``)
    carried by ``_multi_renderer_parity.py`` — the same bar the single-run
    check (c) uses — but on THIS scene it gates a pooled three-seed estimator
    instead of one run (calibration record below).

Bars (the checks are the shared module's (a)–(d)):

  * corr block and floor. The battery's 4×4 / 0.95 for ``multi_lens``. 16×16 /
    0.80 for the dual scene, where the 4×4 ruler reads 0.37 / 0.61 between two
    LEGACY seeds: at 16×16 legacy agrees with itself at 0.886–0.904 /
    0.959–0.963 over three seed pairs, and Metal against legacy reads
    0.883–0.887 / 0.959–0.962 over the same three pairs, i.e. indistinguishable
    from the oracle's own noise. A plane routed to the wrong renderer reads
    ~0 on either ruler (0.0000 measured, by writing every renderer's pixels
    into plane 0).
    RE-CALIBRATED 0.80 -> 0.65 when entry acceptance started keeping each ray
    dealt to a crystal with probability A/(S/2) (``doc/configuration.md``,
    ``proportion``) — the discarding form, since replaced on every route by a
    per-ray weight that traces them all. About half the dealt rays stopped entering, so at the same
    20M every plane got noisier and the oracle stopped agreeing with ITSELF at
    0.80: legacy against legacy now reads 0.775 / 0.794 / 0.769 on renderer[0]
    (0.909 / 0.917 / 0.910 on renderer[1]) over seed pairs 42-43 / 42-44 /
    43-44, and Metal against legacy 0.749 / 0.787 / 0.815 (0.904 / 0.911 /
    0.917) at seeds 42 / 43 / 44 — still indistinguishable from the oracle's
    own noise, so what went red was the floor, not the backend. 0.65 keeps the
    gap the old floor had under the oracle's worst self-agreement (about 0.09 then,
    0.12 now) and is still 0.65 above the wrong-plane break it exists for. The
    alternative, doubling the scene to 40M, was measured on the CUDA mirror
    (not this file's own backend — a deliberate substitution, not a missing
    measurement: both backends project through the same
    ``lm_proj::ProjectExitToPixel`` and read the same legacy oracle, so a 40M
    probe answers the same "does more ray budget restore 0.80" question on
    either one; the 0.65 floor itself, unlike this doubling probe, is NOT
    borrowed — it rests on this file's own 20M seed-pair data above) and
    does not restore the old figure (0.863 against the historical 0.8885 there)
    while doubling the ~35 s single-worker legacy oracle on a CI leg that is
    already near the longest job; so the floor moved and the budget did not.
    This leaves the [0.65, 0.80) band unmonitored: a genuine cross-backend
    divergence landing there (a corr drop of up to ~0.15 from the ~0.80–0.92
    range both backends measure against legacy above) would not fail this
    test, while anything at or below the oracle's own worst self-agreement
    (~0.749–0.783 measured above) is already indistinguishable from noise and
    anything near the wrong-plane break (~0.0) is still caught with a 0.65
    margin. ``corr_floor=0.65`` for this scene is duplicated in
    ``test_cuda_multi_renderer_parity.py``'s ``_SCENES`` — if this value moves
    again, update both files together.
  * ledger tolerance, per scene:
      - single wavelength: 2%. Metal's ``R`` sits 0.27–0.47% below legacy's on
        every renderer of ``multi_lens`` — and by the same six digits in a
        single-renderer session of each renderer alone, and 0.38% on the
        battery's own ``parhelion`` row — so this is the Metal backend's
        baseline against legacy (whose scalar ledger is an fp32 running sum),
        not something the N-plane path adds. 2% is 4× above that baseline and
        12× below a merged slot (0.25 measured, by folding every slot into
        slot 0). The CUDA mirror uses the energy-accounting battery's 0.1%.
      - D65: 5%. The wavelength draw enters ``R`` (Metal samples per ray,
        legacy per batch), and the cross-backend ratio spreads ±1.8% over
        three seeds on the dual scene (0.987 / 1.018 / 0.995 and 0.990 /
        1.012 / 0.996). 5% is above that spread and 10× below a merge (0.39).

The dual scene's pooled energy estimator (calibration record). Until this
scene's ray allocation was reworked to deal every entry its exact share, the
single-run (c) read 0.9977 / 0.9979 at seed 42. That rework (mandated by a
confirmed float-share-sum defect: the float sum of the proportions drifted the
conserved allocation remainder until a legal mixture overran its index vector
and starved a rare entry) re-realizes this scene's legacy stream by
construction — the corrected partition deals the same cumulative totals per
crystal to the ray, but 1–2 rays of marginal-grant placement move per batch,
which shifts the order the legacy arm consumes its RNG in. An equivalent,
unbiased re-realization; any correct partition change does it. The re-energized
stream measured, renderer[0] plane energy at seed 42: 1.0459 on the
intermediate stream, then 1.0589 / 0.9735 / 1.0361 across seeds 42 / 43 / 44 —
an 8.5-point spread that crosses the ±5% bar's upper edge, i.e. a single-run
bar on this scene was a seed lottery: ~1 seed in 3 reds a backend that agrees
with its oracle, while the factor defects (c) exists for — wrong-plane 4.00,
lost plane ~0, merged slot 0.39 on the ledger — sit far outside any band.
Pool, don't widen: the gate is now the ratio of linear Y pooled over the
pre-committed seeds (42, 43, 44), each at this scene's own 20M budget, all
three unconditionally run and counted (no pass-conditioned seed choice,
retries or removal), computed per renderer after pooling and only then
compared against the UNCHANGED ``T_ENERGY_TOL``. Every seed's every renderer
keeps the hard per-run guards: plane shapes, corr floor, PSNR, ledger ratio,
routing and no-fallback proofs; a failure on any one seed fails the test
outright. Per-seed energy ratios print on every run as evidence; they are not
gated. Held-out seeds 45 / 46 / 47 (same estimator, measured off-CI on both
backends, not part of the gate) pool to 1.0090 / 1.0046 per renderer on the
Metal arm and 1.0093 / 0.9959 on the CUDA arm — a family that
scatters inside the band rather than sitting outside it, i.e. realization
variance, not a systematic physics difference between either backend and the
legacy oracle. The seeds/band tuple is pinned by
``test_multi_renderer_parity_estimator.py``; moving either is a calibration
act that updates that file and the CUDA mirror's ``_SCENES`` together.

Post-fix residual of the single-wavelength gap (informational; the bars above
are unchanged by it). The 0.27–0.47% figures were read before PR #380 moved
the long-chain fp32 accumulators — legacy's scalar running sum among them —
to double. After that fix the same ratio, ``R_metal / R_legacy``, was
re-measured on the ``parhelion`` scene alone as a sweep over ``ray_num`` ∈
{1e6, 1e7, 1e8, 1e9}, three seeds each (seed spread ≤ 0.0008 pp):
  1e6 −0.021%, 1e7 +0.013%, 1e8 +0.020%, 1e9 +0.021%.
A good part of what had been attributed to Metal was legacy's own fp32
running sum overestimating. The shape settles the mechanism: the per-decade
increment shrinks about 5× per decade (+0.034 pp → +0.007 pp → +0.001 pp) and
the sign flips between 1e6 and 1e7 — a converging series, not the one-signed,
ever-more-negative divergence that a Metal-side ulp loss in the device-side
atomic XYZ accumulation would produce as N grows. That reads as
summation-order rounding — the two arms adding the same terms in a different
order — not energy being dropped. Extrapolating the last decade's
slope linearly to 1e11 rays (the GUI-reachable ceiling) gives ≈0.023%, about
0.00033 stop, some 300× below the 0.1 stop at which a brightness difference
would be worth acting on. Disposition: closed with no code change — neither
the 2% / 5% bars nor any accumulation path was touched. Scope of that
statement: it is one scene swept over N, not a re-measurement of
``multi_lens``'s 0.27–0.47% or the dual scene's readings, which stand as the
pre-PR #380 baseline they were.

Routing: every Metal arm must report ``routed_backend == "metal"`` and
``fell_back == False`` through the C API (``LUMICE_GetActiveBackend`` /
``LUMICE_GetBackendFallbackFlag``) — this is also the e2e statement that a
multi-renderer config no longer falls back.

Measured on the reference machine (Apple M-series, seed 42 both arms; the
readings are deterministic per backend for a fixed seed):
  multi_lens                 corr(4×4) 0.9863 / 0.9907 / 0.9999, PSNR 40.1 /
                             40.7 / 47.4 dB, energy 0.9954 / 0.9955 / 0.9971,
                             R ratio 0.99527 / 0.99536 / 0.99731
  multi_renderer_parity_dual corr(16×16) 0.8830 / 0.9618, PSNR 20.5 / 17.7 dB,
                             energy 0.9977 / 0.9979, R ratio 0.9873 / 0.9902
PSNR and energy bars and the 4×4 corr floor are the battery's, not re-derived
here; the 16×16 floor and the ledger bars are calibrated above.

``multi_lens`` at 1M instead of 10M. What this scene exists to catch are
factor defects in the N-plane path, and those read the same at either budget
— measured by breaking the Metal kernel three ways and running both:
  plane misrouting, every renderer into plane 0: renderer[0] corr 0.868 /
    energy 4.00 / R 4.00, renderers[1,2] corr 0 / energy 0, at 10M and 1M alike;
  plane misrouting, renderer r into plane r+1: corr 0.003 / 0.964 / 0.003,
    energy 1.74 / 0.80 / 0.72, at 10M and 1M alike (renderer[1]'s corr alone
    stays above 0.95 — its energy and ledger are what red it);
  landed-weight slots merged into slot 0: R[0] 0.250, R[1] and R[2] without a
    denominator, with corr / energy green, at 10M and 1M alike.
The correct build's readings barely move either: corr 0.9866 / 0.9904 / 0.9999
and |R ratio − 1| ≤ 1.1e-4 at 1M, PSNR 33.0 / 33.2 / 39.9 dB against the 13 dB
bar. What the smaller budget does give up is headroom for a PARTIAL defect —
one that moves a plane's energy or ledger by a few percent rather than a
factor — which none of the probes above were sized to measure; the bars, not
the budget, set how small a defect can be caught, and they did not move.

@pytest.mark.slow (shared-lib build: ``./scripts/build.sh -sj release``),
Darwin-only. Runs serially (capi_runner mutates os.environ + a process-global
log callback). Cost is the legacy oracle: ~3 s for ``multi_lens`` at 1M, ~35 s
for the dual scene (a fixed seed pins legacy to one worker).
"""

from __future__ import annotations

import json
import platform
from pathlib import Path

import pytest

from test.e2e.capi_runner import BufferedSimResult, run_scene_capi_buffered
from test.e2e._config_overrides import write_config_with_ray_num
from test.e2e._multi_renderer_parity import (
    Scene,
    check_dual_scene_pooled_parity,
    check_multi_renderer_parity,
    lens_types,
)
from test.e2e._parity_metrics import _DS_BH, _DS_BW
from test.e2e._projection_battery import T_RAW_CORR_DS
from test.e2e.runner import get_project_root

_SEED = 42
_TIMEOUT = 600

_CONFIGS_DIR = get_project_root() / "test" / "e2e" / "configs"

assert _DS_BH == _DS_BW, "the battery's block is square; the Scene rows assume one tile size"
_SCENES = [
    Scene("multi_lens", 3, block=_DS_BH, corr_floor=T_RAW_CORR_DS, ledger_tol=0.02),
    Scene("multi_renderer_parity_dual", 2, block=16, corr_floor=0.65, ledger_tol=0.05),
]

# Per-scene ray budget where this file runs a scene below its config's own (see the module
# docstring for multi_lens). The dual scene is absent: at 10M its renderer[0] corr sits 0.10 over
# the 0.65 floor and at 5M it reads 0.52, so 20M is already the budget that floor was set for.
_RAY_NUM = {"multi_lens": 1_000_000}

pytestmark = pytest.mark.skipif(
    platform.system() != "Darwin", reason="Metal backend is only available on macOS"
)


def _config(config_name: str, tmp_path: Path) -> Path:
    src = _CONFIGS_DIR / f"{config_name}.json"
    if config_name not in _RAY_NUM:
        return src
    return write_config_with_ray_num(src, tmp_path, _RAY_NUM[config_name])


def _run(cfg: Path, backend: str, seed: int, num_renderers: int) -> BufferedSimResult:
    return run_scene_capi_buffered(
        str(cfg), sim_seed=seed, backend=backend, timeout_sec=_TIMEOUT, num_renderers=num_renderers
    )


def _assert_routing(scene: Scene, result: BufferedSimResult, backend: str) -> BufferedSimResult:
    """The per-run routing proof for one arm; the pooled driver calls it for every arm.

    Returns the result so a run_arm closure can be one routing-proven expression.
    """
    if backend == "legacy":
        assert result.routed_backend == "legacy" and not result.fell_back, (
            f"{scene.config}: legacy oracle routed={result.routed_backend!r} "
            f"fell_back={result.fell_back} - env pollution suspected."
        )
        return result
    assert result.routed_backend == backend, (
        f"{scene.config}: routed={result.routed_backend!r} (expected {backend!r}); "
        f"LUMICE_GetActiveBackend did not report {backend.title()}. log tail: {result.log_lines[-5:]}"
    )
    assert not result.fell_back, (
        f"{scene.config}: {backend.title()} was requested for a {scene.num_renderers}-renderer config and "
        f"fell back to legacy CPU - the multi-renderer session is NOT on device. "
        f"log tail: {result.log_lines[-5:]}"
    )
    return result


@pytest.mark.slow
@pytest.mark.parametrize("scene", _SCENES, ids=lambda s: s.config)
def test_metal_multi_renderer_parity(scene: Scene, tmp_path):
    """Each renderer's Metal plane matches its legacy plane; each ledger pair agrees."""
    lens = lens_types(_CONFIGS_DIR, scene.config)
    cfg = _config(scene.config, tmp_path)
    if scene.config == "multi_renderer_parity_dual":
        # The dual scene's D65 energy gate is the shared pooled three-seed
        # estimator (test/e2e/_multi_renderer_parity.py); per-seed structural
        # guards and routing proofs below are unchanged hard asserts.
        check_dual_scene_pooled_parity(
            scene,
            lens,
            lambda seed, backend: _assert_routing(
                scene, _run(cfg, backend, seed, scene.num_renderers), backend
            ),
            "metal",
        )
        return
    legacy = _run(cfg, "legacy", _SEED, scene.num_renderers)
    metal = _run(cfg, "metal", _SEED, scene.num_renderers)
    _assert_routing(scene, legacy, "legacy")
    _assert_routing(scene, metal, "metal")
    check_multi_renderer_parity(scene, lens, legacy, metal, "metal")


@pytest.mark.slow
def test_metal_dual_renderer_functional_smoke(tmp_path):
    """Two distinct device planes complete without a throughput measurement."""
    doc = json.loads((_CONFIGS_DIR / "multi_lens.json").read_text())
    doc["scene"]["ray_num"] = 20_000
    doc["render"] = doc["render"][:2]
    for renderer in doc["render"]:
        renderer["resolution"] = [64, 64]
    cfg = tmp_path / "dual_smoke.json"
    cfg.write_text(json.dumps(doc))
    result = _run(cfg, "metal", _SEED, 2)
    assert result.routed_backend == "metal" and not result.fell_back
    assert len(result.flt_bufs) == len(result.rgb_bufs) == 2
    assert all(float(plane[..., 1].sum()) > 0 for plane in result.flt_bufs)
    assert all(float(plane.sum()) > 0 for plane in result.rgb_bufs)
    assert (result.flt_bufs[0] != result.flt_bufs[1]).any(), "different lenses published the same plane"
