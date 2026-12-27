"""Sensitivity controls for the dual scene's pooled three-seed energy estimator.

The estimator (``test/e2e/_multi_renderer_parity.py``) gates the
``multi_renderer_parity_dual`` D65 energy check on the ratio of linear Y pooled
over the pre-committed seeds (42, 43, 44), per renderer, at the projection
battery's ``T_ENERGY_TOL``. A gate that cannot feel a defect is worse than no
gate, so its sign and scale sensitivity are pinned here against SYNTHETIC
pooled inputs — the pure gate function, no simulator, no shared library, fast
on every platform. Three measured end-to-end defect signatures anchor the
scale (see the Metal parity file's probe record for how each was produced):

  * near-boundary sustained bias — a systematic offset applied identically to
    every seed's native arm; ~6–7% must FAIL, <1% must PASS;
  * wrong-plane misroute — every renderer's energy landing in plane 0 read
    ~4.0 end-to-end on this very scene;
  * lost/merged slot — a renderer's plane or ledger losing its contribution
    read ~0.39 (merged slot) or ~0 (lost plane) end-to-end.

Also pinned here: the estimator contract itself (seeds and band), so an
accidental edit to either fails this fast test instead of silently
recalibrating a shipped gate.
"""

import pytest

from test.e2e._multi_renderer_parity import DUAL_ENERGY_SEEDS, pooled_energy_failures
from test.e2e._projection_battery import T_ENERGY_TOL

_SEED_COUNT = len(DUAL_ENERGY_SEEDS)


def _pooled(ratio: float) -> tuple[list[float], list[float]]:
    """Native/legacy pooled-Y pairs where every renderer carries `ratio` − 1 sustained bias."""
    legacy = [100.0] * 2
    native = [100.0 * ratio] * 2
    return native, legacy


def test_precommitted_seeds_and_band_are_the_calibration_contract():
    # 42 / 43 / 44 at the battery's 5%: the owner-precommitted estimator
    # values. Changing either is a calibration act — update this pin, the
    # calibration record in the Metal parity file, and the CUDA mirror's
    # _SCENES together, under a ruling.
    assert DUAL_ENERGY_SEEDS == (42, 43, 44)
    assert T_ENERGY_TOL == 0.05


def test_sustained_bias_under_one_percent_passes():
    native, legacy = _pooled(1.007)
    assert pooled_energy_failures(native, legacy, "metal") == []


def test_sustained_bias_near_boundary_fails():
    # ~6–7% on every seed: inside no seed's own noise swap, but 1.3+ points
    # past the band. The old single-run bar failed on ~1 seed in 3 of PURE
    # NOISE at this scene; a systematic bias of this size must fail reliably.
    for ratio in (1.065, 1.07, 0.94):
        native, legacy = _pooled(ratio)
        failures = pooled_energy_failures(native, legacy, "metal")
        assert len(failures) == 2, (ratio, failures)


def test_wrong_plane_signature_fails():
    # Measured end-to-end: every renderer into plane 0 reads energy ~4.0 on the
    # receiving plane and ~0 on the lost ones. Both sides must red — pooling
    # over seeds must not average a factor defect back inside the band.
    legacy = [100.0, 100.0, 100.0]
    native = [400.0, 0.0, 0.0]
    failures = pooled_energy_failures(native, legacy, "metal")
    assert len(failures) == 3
    assert all("pooled energy_ratio" in f for f in failures)


def test_merged_slot_signature_fails():
    # Measured end-to-end on the ledger: a merged slot reads ~0.39 with the
    # planes' corr/PSNR green — the estimator must feel a 39% loss directly.
    native, legacy = _pooled(0.39)
    assert len(pooled_energy_failures(native, legacy, "metal")) == 2


def test_renderers_never_cancel_each_other():
    # (c) pools over seeds, never over renderers: a plane that GAINED another
    # renderer's energy (4.0) and a plane that lost it (0.25) must each red on
    # its own — a sum over renderers would read 2.125 and could pass.
    legacy = [100.0, 100.0]
    native = [400.0, 25.0]
    assert len(pooled_energy_failures(native, legacy, "metal")) == 2


def test_exact_agreement_passes():
    native, legacy = _pooled(1.0)
    assert pooled_energy_failures(native, legacy, "cuda") == []


def test_one_seed_of_noise_cannot_trip_the_gate_alone():
    # Pooling's whole point, stated honestly as the trade it is: a single
    # seed's excursion is diluted by the pool — one seed 12% high over the
    # pre-committed three pools to 1.04, inside the band. What surfaces it is
    # the per-seed evidence line the driver prints, not the gate.
    legacy = [300.0]
    native = [212.0 + 100.0]
    assert pooled_energy_failures(native, legacy, "metal") == []
