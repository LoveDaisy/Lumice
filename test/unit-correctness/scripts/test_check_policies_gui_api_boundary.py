"""Direct engine includes from the GUI and Presenter, using isolated source trees."""
from __future__ import annotations

import shutil
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "scripts"))

import check_policies  # noqa: E402

RULE = "gui-api-boundary"
CLIENTS = ("gui/app.cpp", "presenter/core_json_importer.cpp")
ANALYTIC = ["lumice_analytic.h", "lumice_analytic_core.h"]


@pytest.fixture
def src_root(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Path:
    """A scratch tree: the real export-surface declaration and public headers."""
    src = tmp_path / "src"
    shutil.copytree(REPO / "src/include", src / "include")
    (tmp_path / "test/support").mkdir(parents=True)
    (tmp_path / "test/support/lumice_test_api.h").touch()
    (src / "gui").mkdir()
    (src / "util").mkdir()
    (src / "util" / "helper.hpp").write_text("\n", encoding="utf-8")
    for name in ("core/scene_values.hpp", "config/light_config.hpp", "server/server.hpp",
                 "analytic/path_evaluation.hpp", "presenter/scene_document.hpp", "include/private/lumice_base.h"):
        (src / name).parent.mkdir(parents=True, exist_ok=True)
        (src / name).touch()
    (tmp_path / "cmake").mkdir()
    shutil.copy(REPO / "cmake" / "export_surfaces.cmake", tmp_path / "cmake" / "export_surfaces.cmake")
    monkeypatch.setattr(check_policies, "REPO_ROOT", tmp_path)
    monkeypatch.setattr(check_policies, "SRC", src)
    return src


def _violations(src_root: Path, body: str, name: str = "gui/panel.cpp") -> list:
    path = src_root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(body, encoding="utf-8")
    return check_policies.check_gui_api_boundary()


# --- must stay red ------------------------------------------------------------


@pytest.mark.parametrize("line", ['#include "core/optics.hpp"', '#include <config/sim_data.hpp>', '#include "../core/math.hpp"'])
def test_core_and_config_includes_are_flagged(src_root: Path, line: str) -> None:
    out = _violations(src_root, f"{line}\n")
    assert len(out) == 1
    assert out[0].rule == RULE


@pytest.mark.parametrize("client", CLIENTS)
@pytest.mark.parametrize("target", [
    '"core/scene_values.hpp"', '"config/light_config.hpp"', '"server/server.hpp"',
    '<analytic/path_evaluation.hpp>', '"../server/./server.hpp"', '<../config/light_config.hpp>',
    '"src/core/scene_values.hpp"', r'"..\server\server.hpp"', '"util/../server/server.hpp"',
    '"../../test/support/lumice_test_api.h"', '"include/lumice_api_version.h"', '"include/private/lumice_base.h"',
    *(f'"{prefix}{name}"' for name in ANALYTIC for prefix in ("", "include/", "../include/")),
])
def test_forbidden_direct_include_has_location(src_root: Path, client: str, target: str) -> None:
    out = _violations(src_root, f'// comment\n  # include /* why */ {target}\n', client)
    assert len(out) == 1
    assert out[0].render().startswith(f"  src/{client}:2: [{RULE}]")
    assert Path(target[1:-1].replace("\\", "/")).name in out[0].message


@pytest.mark.parametrize("client", CLIENTS)
def test_quotes_search_locally_but_angles_do_not(src_root: Path, client: str) -> None:
    (src_root / client).with_name("lumice_analytic.h").touch()
    out = _violations(src_root, '#include "lumice_analytic.h"\n#include <lumice_analytic.h>\n', client)
    assert [v.line for v in out] == [2]


def test_missing_analytic_surface_cannot_grant_analytic_core(src_root: Path) -> None:
    decl = src_root.parent / "cmake/export_surfaces.cmake"
    text = decl.read_text(encoding="utf-8").split("set(LUMICE_ANALYTIC_SURFACE_HEADERS")[0]
    decl.write_text(text, encoding="utf-8")
    out = _violations(src_root, '#include "lumice_analytic_core.h"\n')
    assert len(out) == 1
    assert out[0].path == decl and "missing ANALYTIC" in out[0].message


def test_public_header_outside_the_surface_is_flagged(src_root: Path) -> None:
    """Any other file in src/include/ — an aggregate header added later, say — is not allowed."""
    (src_root / "include" / "not_a_capability.h").write_text("\n", encoding="utf-8")
    out = _violations(src_root, '#include "not_a_capability.h"\n')
    assert len(out) == 1


def test_include_dir_spelling_is_flagged_even_without_the_file(src_root: Path) -> None:
    """A deleted header cannot come back through the GUI: the `include/` spelling alone is read."""
    out = _violations(src_root, '#include "include/not_a_capability.h"\n', name="gui/app.hpp")
    assert len(out) == 1
    assert out[0].line == 1


def test_missing_declaration_is_a_violation(src_root: Path) -> None:
    (src_root.parent / "cmake" / "export_surfaces.cmake").unlink()
    out = _violations(src_root, '#include "include/lumice_base.h"\n')
    assert len(out) == 1
    assert "declaration missing" in out[0].message


# --- must stay green ----------------------------------------------------------


@pytest.mark.parametrize("client", CLIENTS)
def test_client_includes_pass(src_root: Path, client: str) -> None:
    body = """#include "imgui.h"
#include "util/helper.hpp"
#include "presenter/scene_document.hpp"
#include <vector>
#include <vendor/core/types.hpp>
#include "include/lumice_scene.h"
#include "../include/lumice_base.h"
#include <lumice_analyze.h>
#include "lumice_render.h"
#include <include/lumice_engine.h>
#include "lumice_editor.h"
"""
    assert _violations(src_root, body, client) == []


def test_gui_may_include_shell_headers(src_root: Path) -> None:
    (src_root / "launcher").mkdir()
    (src_root / "launcher/win_engine_loader.h").touch()
    (src_root / "gui/app.hpp").touch()
    body = '#include "gui/app.hpp"\n#include "launcher/win_engine_loader.h"\n'
    assert _violations(src_root, body) == []


def test_capability_follows_export_declaration(src_root: Path) -> None:
    decl = src_root.parent / "cmake/export_surfaces.cmake"
    (src_root / "include/lumice_new.h").touch()
    body = '#include "lumice_new.h"\n'
    assert len(_violations(src_root, body)) == 1
    entry = "  src/include/lumice_base.h"
    text = decl.read_text(encoding="utf-8")
    decl.write_text(text.replace(entry, entry + "\n  src/include/lumice_new.h"), encoding="utf-8")
    assert _violations(src_root, body) == []


def test_commented_include_is_not_a_hit(src_root: Path) -> None:
    assert _violations(src_root, '// #include "lumice_analytic.h"\nint x;\n') == []


def test_engine_bridges_are_not_scanned(src_root: Path) -> None:
    assert _violations(src_root, '#include "lumice_analytic_core.h"\n', name="server/c_api_x.cpp") == []


def test_check_is_registered_in_checks() -> None:
    assert check_policies.check_gui_api_boundary in check_policies.CHECKS
