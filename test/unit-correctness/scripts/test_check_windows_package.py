"""Check release ZIP inventories without a Windows build or pefile dependency."""

import importlib.util
import io
from pathlib import Path
import sys
from types import SimpleNamespace
from unittest.mock import Mock
import zipfile

import pytest

import check_export_surface


BINARIES = {"Lumice.exe", "LumiceGUI.exe", "lumice-engine.baseline.dll", "lumice-engine.x86-64-v3.dll"}
BUNDLE = BINARIES | {"QUICKSTART.md", "examples/quickstart.json", "examples/models/crystal.obj"}


@pytest.fixture
def checker(monkeypatch):
    # Only the PE reader is substituted: imports, exports and inventory checks run normally.
    def read_pe(*, data, fast_load):
        assert fast_load
        name = data.decode().replace("\\", "/")
        symbols = [SimpleNamespace(name=s.encode(), forwarder=None, ordinal=i, address=i)
                   for i, s in enumerate(sorted(check_export_surface.expected("ENGINE", windows_cuda=True)))]
        return SimpleNamespace(
            parse_data_directories=Mock(), get_warnings=lambda: [],
            FILE_HEADER=SimpleNamespace(Machine=0x8664),
            DIRECTORY_ENTRY_EXPORT=SimpleNamespace(symbols=symbols),
            DIRECTORY_ENTRY_IMPORT=[SimpleNamespace(dll=b"vcruntime140.dll", imports=[SimpleNamespace(name=b"malloc")])],
            DIRECTORY_ENTRY_DELAY_IMPORT=(
                [SimpleNamespace(dll=b"lumice-engine.baseline.dll",
                                 imports=[SimpleNamespace(name=b"LUMICE_GetVersionString")])]
                if name.endswith(".exe") else []
            ),
            get_section_by_rva=lambda address: SimpleNamespace(Characteristics=0),
        )

    pefile = SimpleNamespace(
        PE=Mock(side_effect=read_pe),
        DIRECTORY_ENTRY={"IMAGE_DIRECTORY_ENTRY_" + kind: i
                         for i, kind in enumerate(("IMPORT", "DELAY_IMPORT", "EXPORT"))},
        MACHINE_TYPE={"IMAGE_FILE_MACHINE_AMD64": 0x8664},
        SECTION_CHARACTERISTICS={"IMAGE_SCN_MEM_EXECUTE": 0x20000000},
    )
    path = Path(__file__).resolve().parents[3] / "scripts/check_windows_package.py"
    spec = importlib.util.spec_from_file_location("windows_package_under_test", path)
    module = importlib.util.module_from_spec(spec)
    with monkeypatch.context() as imports:
        imports.setitem(sys.modules, "pefile", pefile)
        spec.loader.exec_module(module)
    return module


def check(checker, names):
    with zipfile.ZipFile(io.BytesIO(), "w") as archive:
        for name in sorted(names):
            archive.writestr(name, name.encode())
        checker.check_imports(archive, None)


@pytest.mark.parametrize("separator", ["/", "\\"])
def test_accepts_bundled_data_and_audits_all_four_pes(checker, separator):
    names = BUNDLE | {"examples/", "examples/models/", "examples/README.txt", "ignored.dll/"}
    check(checker, {name.replace("/", separator) for name in names})
    assert {call.kwargs["data"].decode() for call in checker.pefile.PE.call_args_list} == BINARIES
    assert checker.pefile.PE.call_count == 4


@pytest.mark.parametrize("missing", sorted(BINARIES))
def test_rejects_missing_binary(checker, missing):
    with pytest.raises(SystemExit, match="expected exactly two shells and two engines"):
        check(checker, BUNDLE - {missing})


@pytest.mark.parametrize("missing", ["QUICKSTART.md", "examples/quickstart.json"])
def test_requires_onboarding_assets(checker, missing):
    with pytest.raises(SystemExit, match="missing bundled onboarding assets"):
        check(checker, BUNDLE - {missing})


@pytest.mark.parametrize("extra", ["README.md", "other/data.json", "examples/run.cmd", "examples/run.ps1"])
def test_rejects_unexpected_files(checker, extra):
    with pytest.raises(SystemExit, match="unexpected package file"):
        check(checker, BUNDLE | {extra})


@pytest.mark.parametrize("extra", [
    "stray.exe", "examples/stray.DLL", "examples/nested/stray.ExE", "examples/stray.scr", "examples/.dll",
])
def test_rejects_extra_binaries_anywhere(checker, extra):
    with pytest.raises(SystemExit, match="expected exactly two shells and two engines"):
        check(checker, BUNDLE | {extra})


@pytest.mark.parametrize("extra", [
    "examples/../stray.json", "examples/../../stray.json", "examples\\..\\stray.json",
    "/examples/data.json", "C:/examples/data.json", "examples/C:/data.json",
    "examples/data.json:payload.exe", "examples/./data.json", "examples//data.json",
    "examples/stray.dll.", "examples/stray.exe ",
])
def test_rejects_unsafe_paths(checker, extra):
    with pytest.raises(SystemExit, match="unsafe archive path"):
        check(checker, BUNDLE | {extra})


def test_valid_inventory_still_requires_valid_pe_metadata(checker):
    read_pe = checker.pefile.PE.side_effect

    def with_warning(**kwargs):
        pe = read_pe(**kwargs)
        pe.get_warnings = lambda: ["invalid PE fixture"]
        return pe

    checker.pefile.PE.side_effect = with_warning
    with pytest.raises(SystemExit, match="invalid PE fixture"):
        check(checker, BUNDLE)
