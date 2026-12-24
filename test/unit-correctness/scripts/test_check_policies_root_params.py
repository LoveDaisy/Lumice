"""Canonical wire and concrete Metal consumers must fail closed."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "scripts"))
import check_policies

ROOT = Path(__file__).resolve().parents[3]

@pytest.fixture
def tree(tmp_path, monkeypatch):
    src = tmp_path / "src"
    for rel in ("core/shared/pcg_shared.h", "core/backend/metal_trace_backend.mm"):
        dest = src / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text((ROOT / "src" / rel).read_text())
    monkeypatch.setattr(check_policies, "SRC", src)
    return src

def test_canonical_consumers(tree):
    assert not check_policies.check_struct_layout_parity()

@pytest.mark.parametrize("mutation", ["missing", "rename", "type", "order"])
def test_invalid_canonical(tree, mutation):
    path = tree / "core/shared/pcg_shared.h"
    text = path.read_text()
    if mutation == "missing":
        path.unlink()
    elif mutation == "order":
        text = text.replace("uint32_t gen_seed;", "uint32_t swap_field;")
        text = text.replace("uint32_t gen_ray_base;", "uint32_t gen_seed;")
        path.write_text(text.replace("uint32_t swap_field;", "uint32_t gen_ray_base;"))
    else:
        replacements = {
            "rename": ("struct GenRootKernelParams {", "struct Removed {"),
            "type": ("uint32_t gen_seed;", "float gen_seed;"),
        }
        path.write_text(text.replace(*replacements[mutation]))
    assert check_policies.check_struct_layout_parity()

@pytest.mark.parametrize("mutation", ["shadow", "wrong", "missing", "marker", "disconnected"])
def test_invalid_consumer(tree, mutation):
    path = tree / "core/backend/metal_trace_backend.mm"
    text = path.read_text()
    if mutation == "shadow":
        text += "\nstruct GenRootKernelParams { float shadow; };\n"
    elif mutation == "wrong":
        text = text.replace("lm_pcg::GenRootKernelParams", "wrong::GenRootKernelParams")
    elif mutation == "missing":
        text = text.replace("lm_pcg::GenRootKernelParams", "OtherParams")
    elif mutation == "disconnected":
        text = text.replace("lm_pcg::GenRootKernelParams params;", "OtherParams params;")
        text += "\nstruct Marker { lm_pcg::GenRootKernelParams params; };\n"
    else:
        text = "using lm_pcg::GenRootKernelParams;"
    path.write_text(text)
    assert check_policies.check_struct_layout_parity()
