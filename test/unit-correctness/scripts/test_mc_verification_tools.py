"""Independent fixtures for offline kernel and physical/angular verification."""

import json
import struct

import numpy as np
import pytest

from scripts import compare_cuda_sass as sass
from scripts import mc_angular_oracle as oracle


def cubin(kernels, osabi=0x41, flags=0x06007802, abi_version=8):
    """Minimal ELF64 with explicit CUDA ABI/flags and PROGBITS kernel sections."""
    names = bytearray(b"\0.shstrtab\0")
    payloads = bytearray()
    offsets = []
    for name, code in kernels:
        offsets.append((len(names), len(payloads), len(code)))
        names.extend(name.encode() + b"\0")
        payloads.extend(code)
    count = len(kernels) + 2
    data_start = 64 + count*64
    ident = b"\x7fELF\x02\x01\x01" + bytes([osabi, abi_version]) + bytes(7)
    header = struct.pack("<16sHHIQQQIHHHHHH", ident,
                         2, 190, 1, 0, 0, 64, flags, 64, 0, 0, 64, count, 1)
    sections = bytes(64) + struct.pack("<IIQQQQIIQQ", 1, 3, 0, 0, data_start, len(names), 0, 0, 1, 0)
    for name, offset, size in offsets:
        sections += struct.pack("<IIQQQQIIQQ", name, 1, 6, 0, data_start+len(names)+offset, size, 0, 0, 16, 0)
    return header + sections + names + payloads


def test_sass_embedded_arch_and_multiplicity():
    a = cubin([(".text.trace", b"abcd")])
    other = cubin([(".text.trace", b"different")], osabi=51, flags=0x500550, abi_version=7)
    before = sass.kernel_sections(b"host prefix" + a + other + a, 120)
    assert len(before[".text.trace"]) == 2
    assert not sass.compare(before, before)["changed"]
    after = sass.kernel_sections(a + cubin([(".text.trace", b"abce")]), 120)
    assert ".text.trace" in sass.compare(before, after)["changed"]
    assert ".text.trace" in sass.compare(before, sass.kernel_sections(a, 120))["changed"]


@pytest.mark.parametrize("arch,osabi,flags,abi_version,feature_byte", [
    (75, 51, 0x4b054b, 7, 5), (86, 51, 0x560556, 7, 5), (89, 51, 0x590559, 7, 5),
    (120, 41, 0x787805, 8, 5), (120, 0x41, 0x06007802, 8, 2), (89, 0x41, 0x06005904, 8, 4),
])
def test_sass_cuda_abi_architecture_selection(arch, osabi, flags, abi_version, feature_byte):
    blob = cubin([(".text.trace", b"abcd")], osabi=osabi, flags=flags, abi_version=abi_version)
    assert ".text.trace" in sass.kernel_sections(blob, arch)
    # The feature byte in the other layout must never be mistaken for an SM.
    with pytest.raises(sass.CubinError, match=f"no uncompressed sm_{feature_byte} "):
        sass.kernel_sections(blob, feature_byte)


@pytest.mark.parametrize("arch", [89, 120])
@pytest.mark.parametrize("new_osabi,new_flags", [(41, 0x787805), (0x41, 0x06007802)])
def test_sass_mixed_cuda_abis_detect_only_selected_arch_drift(arch, new_osabi, new_flags, tmp_path, capsys):
    def mixed(old_code, new_code):
        return (b"host prefix" + cubin([(".text.trace", old_code)], osabi=51, flags=0x590559, abi_version=7)
                + cubin([(".text.trace", new_code)], osabi=new_osabi, flags=new_flags))

    before, after = tmp_path / "before", tmp_path / "after"
    before.write_bytes(mixed(b"old!", b"new!"))
    args = [str(before), str(after), "--arch", str(arch)]
    after.write_bytes(before.read_bytes())
    assert sass.main(args) == 0
    capsys.readouterr()
    # Mutating only the unselected cubin leaves the selected kernel identical.
    after.write_bytes(mixed(b"old!", b"new?") if arch == 89 else mixed(b"old?", b"new!"))
    assert sass.main(args) == 0
    capsys.readouterr()
    after.write_bytes(mixed(b"old?", b"new!") if arch == 89 else mixed(b"old!", b"new?"))
    assert sass.main(args) == 1
    report = json.loads(capsys.readouterr().out)
    assert report["arch"] == arch
    assert not report["added"] and not report["removed"]
    assert list(report["changed"]) == [".text.trace"]
    assert len(report["changed"][".text.trace"]["before"]) == 1
    assert len(report["changed"][".text.trace"]["after"]) == 1


def test_sass_unknown_cuda_abi_is_rejected():
    with pytest.raises(sass.CubinError, match="unsupported CUDA ELF OS ABI"):
        sass.kernel_sections(cubin([(".text.trace", b"abcd")], osabi=0), 120)


def test_sass_added_removed_and_filter():
    before = sass.kernel_sections(cubin([(".text.trace", b"a"), (".text.old", b"b")]), 120)
    after = sass.kernel_sections(cubin([(".text.trace", b"a"), (".text.new", b"b")]), 120)
    report = sass.compare(before, after)
    assert report["removed"] == [".text.old"] and report["added"] == [".text.new"]
    assert not sass.compare(before, after, r"\.trace$")["changed"]
    with pytest.raises(sass.CubinError, match="at least one"):
        sass.compare(before, after, "nonexistent")


def test_sass_name_normalization_is_opt_in_and_rejects_collisions():
    names = [".text.cuda_trace_backend_cu_" + token + "_trace" for token in ("12345678", "abcdefab")]
    a, b = [cubin([(name, b"1234")]) for name in names]
    assert sass.compare(sass.kernel_sections(a, 120), sass.kernel_sections(b, 120))["removed"]
    assert sass.kernel_sections(a, 120, True) == sass.kernel_sections(b, 120, True)
    with pytest.raises(sass.CubinError, match="collision"):
        sass.kernel_sections(cubin([(n, b"1234") for n in names]), 120, True)


def test_sass_invalid_input_fails_closed(tmp_path, capsys):
    a = cubin([(".text.trace", b"abcd")])
    with pytest.raises(sass.CubinError):
        sass.kernel_sections(a[:-1], 120)
    with pytest.raises(sass.CubinError):
        sass.kernel_sections(a, 80)
    before, after = tmp_path / "before", tmp_path / "after"
    before.write_bytes(a)
    after.write_bytes(cubin([(".text.trace", b"abce")]))
    assert sass.main([str(before), str(before)]) == 0
    assert sass.main([str(before), str(after)]) == 1
    assert sass.main([str(before), str(after), "--arch", "80"]) == 2
    assert "ERROR" in capsys.readouterr().err


def test_world_moments_detect_equal_energy_wrong_roll_and_axial_sign():
    world = np.tile([.6, 0, -.8], (32, 1))
    weights = np.ones(32)
    before = oracle.observe(world, weights)
    assert before[0] == 1 and sum(before[7:]) == 1
    for wrong in (world * [-1, 1, 1], world * [1, 1, -1]):
        after = oracle.observe(wrong, weights)
        assert before[0] == after[0]
        report = oracle.compare_moments([before, before], [after, after], paired=True)
        assert "energy" not in report["rejected"] and report["rejected"]
    assert not oracle.compare_moments([before, before], [before, before])["rejected"]
    # A missed root still occupies its denominator slot.
    assert oracle.observe(np.vstack([world, world]), np.r_[weights, weights*0])[0] == .5


def test_angular_se_and_invalid_data():
    a, b = np.zeros((3, 15)), np.ones((4, 15))
    assert len(oracle.compare_moments(a, b)["rejected"]) == 15
    with pytest.raises(ValueError):
        oracle.compare_moments(a, b, paired=True)
    with pytest.raises(ValueError):
        oracle.observe([[0, 0, 0]], [1])
    with pytest.raises(ValueError):
        oracle.compare_moments(a[:1], b)
    with pytest.raises(ValueError):
        oracle.observe([[1, 0, 0]], [np.nan])


def test_prism_nearest_plane_support_and_basal_obstruction():
    # Positive transmission outside a float air cap, independently traced.
    z, t = -.552004, .8338414526009823
    x = -np.sqrt(1-z*z-t*t)
    position = [oracle.APOTHEM, -.08833753856671597, .17497046883042977]
    outgoing, weight, hit = oracle.trace_prism([[x, t, z]], [position], 0, 2, 1.31, .35)
    assert hit[0] == 2 and weight[0] > 0
    np.testing.assert_allclose(np.linalg.norm(outgoing[0]), 1, atol=1e-14)
    position[2] = -.1749
    _, weight, hit = oracle.trace_prism([[x, t, z]], [position], 0, 2, 1.31, .35)
    assert hit[0] == 7 and weight[0] == 0
    with pytest.raises(ValueError, match="no positive"):
        oracle.audit_prism35_support(None, [[x, t, z]], [position])
    # An absolute incidence epsilon must not swallow a very thin basal slab.
    _, weight, _ = oracle.trace_prism([[-np.sqrt(.75), .5, 0]],
                                      [[oracle.APOTHEM, 0, 1e-15]], 0, 2, 1.31, 1e-18)
    assert weight[0] == 0


def test_angular_cli_rejects_energy_blind_mutation(tmp_path, capsys):
    before, after = tmp_path / "before.npz", tmp_path / "after.npz"
    d = np.tile([.6, 0, -.8], (3, 32, 1))
    w = np.ones((3, 32))
    np.savez(before, directions=d, weights=w)
    np.savez(after, directions=d * [1, 1, -1], weights=w)
    assert oracle.main(["compare", str(before), str(before)]) == 0
    assert oracle.main(["compare", str(before), str(after), "--paired"]) == 1
    assert "octant" in capsys.readouterr().out
    invalid = tmp_path / "unnamed.npy"
    np.save(invalid, d)
    assert oracle.main(["compare", str(invalid), str(after)]) == 2
