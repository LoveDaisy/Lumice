#!/usr/bin/env python3
"""Deterministic engineering-policy checks for Lumice.

This is the *executable* half of the policy documents under doc/: it verifies the
code itself, not a human's promise that they followed a rule. Run by the CI
`policy` job and by the local pre-commit hook (scripts/hooks/pre-commit). Exit
code is 0 when clean, 1 when any violation is found (each printed as file:line).

Checks:
  1. env-getenv-centralization — std::getenv("LUMICE_...") may appear ONLY in
     src/util/env_knobs.cpp. Everything else must route through util/env_knobs
     (doc/env-var-policy.md).
  2. env-knob-registration — every LUMICE_* name read in env_knobs.cpp must be
     documented in doc/env-var-policy.md, so the knob is discoverable.
  3. gui-api-boundary — src/gui/** must not #include "core/..." or "config/...",
     and of the public headers under src/include/ it may include only the
     engine's capability headers (lumice_base/scene/render/editor/engine/raypath.h:
     the engine export surface of cmake/export_surfaces.cmake minus the analytic
     family). The GUI talks to core only through the C API.
  4. reconciler-widget-include — gui_state_reconcile.cpp must not #include a
     second widget domain (only RECONCILE_ALLOWED_GUI_INCLUDES is permitted).
     The reconciler is the single owner of effects; a reverse dependency on a
     widget is the shape that governance is meant to prevent. Register a push
     handler instead (doc/gui/gui-state-governance.md §4 支柱 2).
  5. no-using-namespace — `using namespace` is banned in src/ (AGENTS.md).
  6. struct-layout-parity — canonical/mirror struct pairs (currently just
     `GenRootKernelParams` between pcg_shared.h and metal_trace_backend.mm) must
     have identical ordered (type, name) field lists. Catches same-size field
     reorders that sizeof-based `static_assert`s do not detect (scrum-328.2
     Step 6).
  7. no-config-by-value-copy — ConfigScratch (the internal parse buffer in
     server/c_api_scene_internal.hpp, formerly the public LUMICE_Config) owns heap
     allocations via its raypath_color pointer (v4.8) AND each
     compositions[i]'s term_ids/term_counts pointers (v4.9). The check also covers LUMICE_ComplexComposition (each record is now
     an owning type on its own). Copying either struct by value (copy-init,
     direct-init, list-init, by-value parameter, or later-line assignment
     `y = x;`) aliases the same heap blocks and double-frees on double Release.
     Route through pointer or `const &`, and manage lifetime via the type's
     Create/Set / Release C API (or lumice::ConfigOwningGuard).
  8. gui-state-field-tier-registration — every top-level field of
     `struct GuiState` (src/gui/gui_state.hpp) must be registered in EXACTLY
     one of the two tables in src/gui/gui_state_tiers.hpp: `kFieldTierTable`
     (a governed tier — struct-hard/soft, display, view, session) or
     `kDerivedFieldsExcludeList` (runtime-derived / not governed). Adding a
     new GuiState field without touching the tiers header is a violation.
     Closes the "unregistered field silently escapes governance" loophole
     that scrum-gui-state-reconcile T0 (reconcile-foundation) was built to
     prevent (doc/gui/gui-state-governance.md).
  9. no-msvc-unsafe-builtin — src/ and test/ must not use GCC/Clang-only
     `__builtin_popcount*` / `__builtin_ctz*` / `__builtin_clz*` intrinsic
     families (MSVC C3861); use `lumice::PopCount` (src/util/bit_utils.hpp)
     or an equivalent portable helper. The same scope rejects the non-standard
     math constants M_E, M_LOG2E, M_LOG10E, M_LN2, M_LN10, M_PI, M_PI_2,
     M_PI_4, M_1_PI, M_2_PI, M_2_SQRTPI, M_SQRT2, M_SQRT1_2 (MSVC C2065
     by default); use local constexpr constants of the required type/precision,
     not a global _USE_MATH_DEFINES switch. Only these builtin families and
     complete math-macro names are pinned, not arbitrary __builtin_* or M_*.
  10. no-default-constructed-crystal-slots — no `std::vector<Crystal>` in src/
     may be sized by `resize()`, `assign(n)`, or a count-ctor, and none may be
     grown with an argument-less `emplace_back()`. All four produce
     default-constructed `Crystal` elements: `face_cnt == 0`, no polygon faces,
     `fn_period_ == -1`, null normal/distance tables. That state is the same
     one the closed-form validity gate returns for a degenerate crystal, so
     consumers that iterate the container cannot tell "never filled in" from
     "legitimately empty", and a partially-filled container (e.g. a per-ci loop
     that `continue`s on empty populations) silently hands out untouched slots.
     Every such container must instead be filled element-by-element with real
     crystals via `push_back`/`emplace_back(args...)`, so its size and its
     populated prefix are the same thing by construction. The invariant is
     pinned here rather than in a comment because the failure is silent: a
     default slot reads as a valid empty crystal all the way to the GPU.
  11. gui-test-suite-args-sync — scripts/regen_gui_test_refs.py's SUITE_FILTER_EXPR
     must match the gui_test correctness-pool `--filter` invocation in
     scripts/test.sh. The two are independent hand-maintained copies (bash vs.
     Python, so they cannot share a single literal) of the same exclusion list;
     letting them drift silently recalibrates GUI visual-regression thresholds
     under a condition CI no longer actually asserts under — this exact class of
     drift (isolated `--filter <group>` vs. the full suite) previously made
     committed references optimistic (see test/AGENTS.md's reference-regeneration
     section).
  12. no-bare-print — no raw printf / fprintf / std::cout / std::cerr under
     src/; diagnostics go through the logger (ILOG_* or GUI_LOG_*). A bare
     print bypasses the unified sinks, the level filter and the format, so it
     is invisible exactly where a user looks. Two named exemptions, not a
     per-line escape hatch: src/main.cpp (its stdout IS the CLI's product
     output, two lines of which are parsed contracts) and src/util/fatal.hpp
     (single owner of the pre-abort trap — call lumice::FatalAbort instead of
     hand-rolling print-then-abort). Scans .cu/.metal too, so a GPU backend
     cannot reopen the side channel; test/ is deliberately out of scope.
  13. user-defaults-single-write-path — the personal-defaults override file has
     ONE writer under src/: WriteUserDefaultsFile is called from exactly one
     place (defaults_diff.cpp's WriteActiveOverlayDoc), and kUserDefaultsFileName
     is named only by the store that owns it (src/gui/user_defaults.*). The rule
     exists because the file once had two write paths: the defaults panel's move
     to the copy model changed the callers and copied the implementation, leaving
     the superseded read-mutate-write wrappers in place — unreachable, and still
     asserting in a comment that they were the only place a key gets written.
     Both halves are regex, so neither proves a second path does not exist; the
     limits are enumerated at the check's own docstring.
  14. pytest-invocation-marker — a pytest call site (test/CMakeLists.txt's
     add_test, scripts/*.sh, doc/**/*.md and AGENTS.md fenced recipes) that
     names a `.py` target must pass its own `-m`. Without one it inherits
     pyproject.toml's `addopts = ["-m", "not slow"]`, and a slow-only target
     then collects ZERO tests — silently from a script or doc, as a ctest
     FAILURE (pytest exit 5) from an add_test. Both have happened once each.
     The criterion is syntactic and its misses are enumerated at the rule's
     definition below, per AGENTS.md's "the checker is the rule, not an
     approximation of it" discipline.
     This rule also introduces the first WARNING-not-violation diagnostic in
     this file (an unterminated Markdown fence writes to stderr and leaves the
     exit code alone): "the checker cannot parse this" and "the repo violates
     the rule" are different facts and get different exits. The next rule's
     author should reuse that channel rather than invent a second one — said by
     position, because a rule number written here rots the moment one is added.
  15. msvc-string-literal-limit — no raw string literal under src/ may exceed
     16384 bytes of body. MSVC caps a single string literal at that size and
     reports C2026 ("string too big, trailing characters truncated"); GCC,
     Clang and VS 2026 do not, so the failure is invisible on every leg of CI
     except the one that publishes Windows binaries. It has happened once: the
     GLSL fragment-shader sources embedded in src/gui/preview_renderer.cpp grew
     past the cap across many small shader edits and broke the release build
     with nothing red beforehand. The fix is free — adjacent string literals
     concatenate at compile time, so splitting one literal into two changes not
     a single byte of the program — which is exactly why the cap is worth
     pinning mechanically instead of remembering.

  16. no-render-in-benchmark-poll — RunBenchmarkPass (src/main.cpp) must not
     call LUMICE_AcquireResultFrame, nor the file's three wrappers around it
     (SaveRenderResults / SaveCompositeResults / PrintStats). Acquiring a frame
     runs a full DoSnapshot plus per-pixel sRGB conversion; doing that once per
     poll is charged to the throughput number the pass exists to report. It has
     happened once (retired in f717a8f5): the render tax dominated wall time,
     starved drain-window closure, and on CUDA kept an unbounded session alive
     long enough to trip the 32-bit device PCG ray-index cap, i.e. a silent
     fallback to legacy plus a hang. The rule is a source scan and not a timing
     test because putting the defect back was *measured* to move CPU wall time
     by 1.01x and Metal by 0.88x — no wall-clock oracle in this repo can see it,
     while "did the pass acquire a frame at all" is answerable without a run.
  17. no-test-symbol-in-src — the LUMICE_TEST_ prefix must not appear in any
     source under src/, the public headers in src/include/ included. It names the test-only
     export surface (test/support/lumice_test_api.h, built into the
     liblumice_testapi shared library for the pytest ctypes harness), which is
     kept apart from the product C API on purpose: a test-only entry point in
     the product ABI is the shape the owner rejected. Comments are blanked
     first, so prose that names the prefix to explain this rule is not a hit.
  18. analytic-symbol-scope — the boundary between the two families of public
     headers under src/include/, both directions: (a) an engine header (the
     lumice_*.h capability headers: every
     src/include/*.h outside the analytic family) never spells
     LUMICE_ANALYTIC_ — declaring or naming an analytic function there would be
     a second definition of what lumice_analytic_core.h defines; (b) an analytic
     header (the family is LUMICE_ANALYTIC_SURFACE_HEADERS of
     cmake/export_surfaces.cmake: lumice_analytic_core.h + lumice_analytic.h)
     names no other LUMICE_ identifier, so it shares no type with the engine headers and a
     consumer of the published header never compiles against the engine's
     (doc/interfaces/analytic-api.md section 7). Code is not restricted: the engine
     libraries export the analytic capability (lumice_analytic_core.h), so
     shells and bridges may call it. Each library's export list is generated
     from the headers export_surfaces.cmake gives it, so (a) is also what keeps
     a second copy of an analytic declaration out of liblumice's exports.
  19. layer-inversion — every `#include "..."` under src/ points at the same
     or a lower layer. The layers and the files each one owns are declared in
     ONE place, cmake/lumice_layers.cmake, which CMake also reads (the
     foundation list is lumice_foundation_obj's source set, so what the gate
     calls "foundation" and what liblumice_analytic links are the same list).
     Three findings besides an inverted edge: a src/ file the manifest does not
     own (UNOWNED — a new file must be placed, or the gate would silently stop
     seeing it), a manifest entry naming no file, and a manifest line outside
     the restricted syntax the header of that file states. Existing inversions
     are listed in cmake/lumice_layer_allowlist.txt, which only shrinks: an
     entry whose edge no longer exists is itself a violation (STALE), so a fix
     cannot leave its exemption behind for the next inversion to reuse. The
     shell (src/gui/, src/launcher/, src/main.cpp) is not layered here — the
     gui-api-boundary rule owns it — but it counts as above every layer, so a
     layered file including a shell file is an inversion too.

  20. raypath-typed-boundary — public raypath values and their transitive in-tree
      header closure never include query execution, codecs, detail or JSON; public
      query facades may include declarations but not detail/codec implementations
      (or JSON directly through a raypath header). The C bridge does not include
      raypath/detail, and codec implementations do not include query entry headers.
      Both quoted and angle-bracket in-tree includes are checked.

Add a new check as a function returning a list of Violation and append it to
CHECKS, and add a numbered entry above. Keep each check deterministic and
artifact-inspecting.
"""
from __future__ import annotations

import re
import sys
from dataclasses import dataclass
from pathlib import Path

# Anyone overriding this to point the checks at another tree must rebind it in
# every module that imported it, not just this one: `from check_policies import
# REPO_ROOT` copies the value, so a later assignment here is invisible to the
# importer. The two bindings then disagree silently, and the split does not
# surface where it is made — Violation.render() below resolves the name in this
# module, while an importer's own path handling resolves its private copy. Rebind
# one and everything works until the first violation reaches the renderer, which
# is the only code path taken when there is something to report.
REPO_ROOT = Path(__file__).resolve().parent.parent
SRC = REPO_ROOT / "src"
ENV_KNOBS_CPP = SRC / "util" / "env_knobs.cpp"
POLICY_DOC = REPO_ROOT / "doc" / "env-var-policy.md"

CXX_SUFFIXES = {".cpp", ".cc", ".hpp", ".h", ".mm", ".inl"}

# The bare-print rule scans GPU sources too, so a CUDA/Metal backend cannot
# reintroduce a stderr side channel that bypasses the logger. This is a SEPARATE
# set rather than a widening of CXX_SUFFIXES on purpose: the other checks in this
# file were written and validated against host C++ only, and sweeping .cu/.metal
# into all of them at once would change ten rules' scope as a side effect of
# adding one. Widen CXX_SUFFIXES itself only after auditing each check.
#
# TWO checks share this set today — no-bare-print and msvc-string-literal-limit —
# so a change here moves both, and both must be re-audited before it lands. The
# name still says "print" because it was written for one consumer; renaming it to
# something scope-neutral is a real debt, deliberately deferred rather than paid
# on the release-unblocking change that added the second consumer. The trigger to
# pay it: a THIRD consumer. At that point a name that describes only the first
# one has stopped being a historical accident and started being misleading, and
# the rename should be done then rather than re-argued.
#
# That same trigger covers a second debt, so the two get settled in one pass
# rather than being rediscovered separately: the two consumers also carry a
# duplicated `sorted(SRC.rglob("*"))` + suffix-filter walk. Two inlined copies
# are cheaper to read than a helper; a third is the point where the helper wins.
PRINT_SCAN_SUFFIXES = CXX_SUFFIXES | {".cu", ".cuh", ".metal"}

# The only two translation units under src/ allowed to write to a stdio stream.
# Both are exceptions with a name and an owner, which is why the rule needs no
# per-line escape hatch and no "print followed by abort" pattern matching:
#   - main.cpp    : the CLI's stdout IS its product output, not logging. Two of
#                   its lines are parsed by the e2e suite ([BENCHMARK] json and
#                   ColorClassSignal:), so a log prefix would break the harness.
#   - util/fatal.hpp : the single owner of the pre-abort trap, where unbuffered
#                   stderr is the point (see the rationale in that header).
BARE_PRINT_ALLOWED = frozenset(
    {
        SRC / "main.cpp",
        SRC / "util" / "fatal.hpp",
    }
)


@dataclass
class Violation:
    path: Path
    line: int
    rule: str
    message: str

    def render(self) -> str:
        rel = self.path.relative_to(REPO_ROOT)
        return f"  {rel}:{self.line}: [{self.rule}] {self.message}"


def cxx_sources(root: Path):
    for p in sorted(root.rglob("*")):
        if p.suffix in CXX_SUFFIXES and p.is_file():
            yield p


def strip_comments(text: str) -> str:
    """Replace // and /* */ comments with spaces, preserving offsets and newlines.

    Respects string and char literals so that `//` or `/*` inside a literal (e.g.
    a "LUMICE_..." env name or a URL) is NOT mistaken for a comment. Newlines are
    kept so line numbers stay accurate.

    Known limitation: C++11 raw string literals (R"delim(...)delim") are not
    parsed specially — a raw string containing `//`, `/*`, or a getenv("LUMICE_…")
    fragment could be mis-handled. The codebase DOES use them (the embedded GLSL
    sources in src/gui/preview_renderer.cpp and src/gui/crystal_renderer.cpp), so
    this is an active gap, not a theoretical one. What saves it today is an
    accident: `R"delim(` opens with a quote, so the body is read as an ordinary
    string literal and preserved verbatim — until a body containing an odd number
    of `"` characters desyncs the state machine, after which a `//` inside the
    body is treated as a real comment and blanked. The msvc-string-literal-limit
    rule therefore does NOT come through here: it needs the closing delimiter
    intact to find a literal at all, and a blanked one makes an oversized literal
    disappear from the scan rather than report.
    """
    out = []
    i, n = 0, len(text)
    state = "code"  # code | line_comment | block_comment | string | char
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if state == "code":
            if c == "/" and nxt == "/":
                state = "line_comment"
                out.append("  ")
                i += 2
                continue
            if c == "/" and nxt == "*":
                state = "block_comment"
                out.append("  ")
                i += 2
                continue
            if c == '"':
                state = "string"
                out.append(c)
            elif c == "'":
                state = "char"
                out.append(c)
            else:
                out.append(c)
            i += 1
        elif state == "line_comment":
            out.append("\n" if c == "\n" else " ")
            if c == "\n":
                state = "code"
            i += 1
        elif state == "block_comment":
            out.append("\n" if c == "\n" else " ")
            if c == "*" and nxt == "/":
                out.append(" ")
                i += 2
                state = "code"
                continue
            i += 1
        elif state in ("string", "char"):
            out.append(c)
            if c == "\\":  # escape: copy next char verbatim
                if nxt:
                    out.append(nxt)
                    i += 2
                    continue
            elif (state == "string" and c == '"') or (state == "char" and c == "'"):
                state = "code"
            i += 1
    return "".join(out)


def code_lines(path: Path):
    """Yield (lineno, original_line, code_only_line) with comments blanked out."""
    text = path.read_text(encoding="utf-8", errors="replace")
    stripped = strip_comments(text)
    originals = text.splitlines()
    codes = stripped.splitlines()
    for idx, code in enumerate(codes):
        original = originals[idx] if idx < len(originals) else ""
        yield idx + 1, original, code


GETENV_LUMICE = re.compile(r'getenv\s*\(\s*"(LUMICE_[A-Z0-9_]+)"')
# Catches "core/..", <core/..>, and relative "../core/.." forms. The \b before
# (core|config) keeps it from matching substrings like "score/" or "mycore/".
GUI_FORBIDDEN_INCLUDE = re.compile(r'#\s*include\s*[<"][^">]*\b(core|config)/')
USING_NAMESPACE = re.compile(r"\busing\s+namespace\b")
# `\w*` after the family root absorbs all known length suffixes (`ll`, `l`,
# `s`, `g`) without enumerating each. Only the popcount/ctz/clz families are
# pinned: PR#182 was specifically about `__builtin_popcountll`; extend the
# alternation when a new MSVC-unsafe family surfaces.
MSVC_UNSAFE_BUILTIN = re.compile(r"\b__builtin_(?:popcount|ctz|clz)\w*")
# Non-standard math constants listed by Microsoft's CRT Math Constants reference:
# https://learn.microsoft.com/en-us/cpp/c-runtime-library/math-constants
# PR#551, Windows MSVC x86_64, run 41119762293: M_PI escaped local checks
# and failed with C2065. Match complete names, not arbitrary M_* identifiers.
MSVC_UNSAFE_MATH_MACRO = re.compile(
    r"\b(?:M_E|M_LOG2E|M_LOG10E|M_LN2|M_LN10|M_PI|M_PI_2|M_PI_4|"
    r"M_1_PI|M_2_PI|M_2_SQRTPI|M_SQRT2|M_SQRT1_2)\b"
)
# Stream-writing calls that bypass the logger's sinks / level filter / format.
# Buffer-writing formatters (snprintf, vsnprintf, sprintf, asprintf) are NOT
# listed: they produce a string, they do not emit output, so they are not a
# logging bypass. The leading \b is what excludes them: there is no word boundary
# before `printf` inside `snprintf`, so the buffer forms cannot match, while the
# `v?f?` prefix admits the four stream forms (printf/fprintf/vprintf/vfprintf)
# that can. std::endl/std::flush need no entry: they cannot appear without one of
# the stream objects below.
#
# The `std::` on the stream form is optional, and the trailing `<<` is what makes
# that safe — it distinguishes a stream write from a variable that merely happens
# to be named `cerr`. Matching the unqualified spelling is not redundant with the
# `using namespace` ban: that check is bound to CXX_SUFFIXES and so does not see
# .cu/.metal, and extending it there would be wrong rather than merely noisy,
# since GPU dialects require namespace imports (`using namespace metal;` heads
# lumice_trace.metal, and CUDA has the same idiom for cooperative_groups). This
# rule therefore carries its own weight on GPU sources instead of resting on a
# premise that does not hold there.
BARE_PRINT_CALL = re.compile(r"\b(?:std::)?(?:v?f?printf|puts|fputs|fputc|putc|putchar)\s*\(")
BARE_PRINT_STREAM = re.compile(r"\b(?:std::)?(?:cout|cerr|clog)\s*<<")


def check_getenv_centralization() -> list[Violation]:
    out: list[Violation] = []
    for path in cxx_sources(SRC):
        if path == ENV_KNOBS_CPP:
            continue
        for lineno, _orig, code in code_lines(path):
            if GETENV_LUMICE.search(code):
                out.append(
                    Violation(
                        path,
                        lineno,
                        "env-getenv-centralization",
                        'std::getenv("LUMICE_...") is only allowed in '
                        "src/util/env_knobs.cpp; route this knob through util/env_knobs "
                        "(doc/env-var-policy.md).",
                    )
                )
    return out


def check_env_knob_registration() -> list[Violation]:
    out: list[Violation] = []
    if not ENV_KNOBS_CPP.exists():
        return out
    doc_text = POLICY_DOC.read_text(encoding="utf-8") if POLICY_DOC.exists() else ""
    for lineno, _orig, code in code_lines(ENV_KNOBS_CPP):
        for m in GETENV_LUMICE.finditer(code):
            name = m.group(1)
            if name not in doc_text:
                out.append(
                    Violation(
                        ENV_KNOBS_CPP,
                        lineno,
                        "env-knob-registration",
                        f"{name} is read here but not documented in "
                        "doc/env-var-policy.md; register it in the A-class table.",
                    )
                )
    return out


GUI_INCLUDE_TARGET = re.compile(r'^\s*#\s*include\s*[<"]([^">]+)[">]')


def _gui_capability_headers() -> set[str] | Violation:
    """File names under src/include/ that src/gui/ may include: the engine export surface minus
    the analytic family, both read from cmake/export_surfaces.cmake (the same partition
    analytic-symbol-scope reads), so a new capability header needs no edit here."""
    decl = REPO_ROOT / EXPORT_SURFACES_REL
    try:
        surfaces = parse_export_surfaces(decl.read_text(encoding="utf-8"))
    except FileNotFoundError:
        return Violation(decl, 1, "gui-api-boundary", "export-surface declaration missing")
    except RestrictedCMakeError as e:
        return Violation(decl, e.line, "gui-api-boundary", f"unreadable export-surface declaration: {e}")
    analytic = set(surfaces.get("ANALYTIC", []))
    return {Path(rel).name for rel in surfaces.get("ENGINE", []) if rel not in analytic}


def _public_header_name(path: Path, target: str) -> str | None:
    """The src/include/ file name an include resolves to, or None when it resolves elsewhere.

    Search order is the include path's: the including file's directory, then src/, then
    src/include/. A spelling through `include/` names the public directory even when no such
    file exists, so a header that was deleted cannot come back through the GUI unnoticed."""
    public = (SRC / PUBLIC_INCLUDE_REL).resolve()
    for base in (path.parent, SRC, SRC / PUBLIC_INCLUDE_REL):
        candidate = (base / target).resolve()
        if candidate.is_file():
            return candidate.name if candidate.parent == public else None
    parts = Path(target).parts
    if len(parts) >= 2 and parts[-2] == PUBLIC_INCLUDE_REL.name:
        return parts[-1]
    return None


def check_gui_api_boundary() -> list[Violation]:
    out: list[Violation] = []
    gui = SRC / "gui"
    if not gui.exists():
        return out
    allowed = _gui_capability_headers()
    if isinstance(allowed, Violation):
        return [allowed]
    listed = ", ".join(sorted(allowed))
    for path in cxx_sources(gui):
        for lineno, _orig, code in code_lines(path):
            m = GUI_FORBIDDEN_INCLUDE.search(code)
            if m:
                out.append(
                    Violation(
                        path,
                        lineno,
                        "gui-api-boundary",
                        f'src/gui/ must not #include "{m.group(1)}/..."; use the C '
                        "API headers (src/include/lumice_*.h) instead.",
                    )
                )
                continue
            inc = GUI_INCLUDE_TARGET.match(code)
            if not inc:
                continue
            name = _public_header_name(path, inc.group(1))
            if name is not None and name not in allowed:
                out.append(
                    Violation(
                        path,
                        lineno,
                        "gui-api-boundary",
                        f"src/gui/ may include only the engine's capability headers from "
                        f"src/include/ ({listed}); `{name}` is not one of them.",
                    )
                )
    return out


# reconciler-widget-include: gui_state_reconcile.cpp is the "single owner of effects" reconciler.
# T1 (task-color-migration) landed one concrete-widget dependency in it — `#include "gui/
# color_window.hpp"` to call PushDisplayState — which inverts the intended layering direction
# (widget depends on reconciler abstraction, not the reverse). That is acceptable for a SINGLE
# domain but must not accrete: the moment a second `need_X_push` display channel would add a
# second widget-header include here, the author must instead introduce a push-handler registration/
# dispatch abstraction (doc/gui/gui-state-governance.md §4 支柱 2). The inline comment + doc were the
# only guard, i.e. a soft constraint; this gate hardens it (决策公理 a09). Any `#include "gui/..."`
# in this file outside the allowlist below fails — forcing exactly that evaluation.
RECONCILE_CPP = SRC / "gui" / "gui_state_reconcile.cpp"
RECONCILE_GUI_INCLUDE = re.compile(r'#\s*include\s*"(gui/[^"]+)"')
# Grandfathered includes. `gui_state_reconcile.hpp` = own header; `gui_state.hpp` = pure data
# struct (a tier below, not a widget); `color_window.hpp` = the single T1 reverse-include. Adding
# a NEW widget-header entry here without introducing the abstraction is the thing to stop, so
# extending this set is a deliberate reviewed act, not a silent edit.
RECONCILE_ALLOWED_GUI_INCLUDES = frozenset(
    {
        "gui/gui_state_reconcile.hpp",
        "gui/gui_state.hpp",
        "gui/color_window.hpp",
    }
)


def check_reconciler_widget_include() -> list[Violation]:
    out: list[Violation] = []
    if not RECONCILE_CPP.exists():
        return out
    for lineno, _orig, code in code_lines(RECONCILE_CPP):
        m = RECONCILE_GUI_INCLUDE.search(code)
        if m and m.group(1) not in RECONCILE_ALLOWED_GUI_INCLUDES:
            out.append(
                Violation(
                    RECONCILE_CPP,
                    lineno,
                    "reconciler-widget-include",
                    f'gui_state_reconcile.cpp must not add #include "{m.group(1)}": the '
                    "reconciler is the single owner of effects and must not reverse-depend on a "
                    "second widget domain. Introduce a push-handler registration/dispatch "
                    "abstraction instead (doc/gui/gui-state-governance.md §4 支柱 2), or if this is a "
                    "pure data/utility header, add it to RECONCILE_ALLOWED_GUI_INCLUDES.",
                )
            )
    return out


def check_no_using_namespace() -> list[Violation]:
    out: list[Violation] = []
    for path in cxx_sources(SRC):
        for lineno, _orig, code in code_lines(path):
            if USING_NAMESPACE.search(code):
                out.append(
                    Violation(
                        path,
                        lineno,
                        "no-using-namespace",
                        "`using namespace` is banned in src/ (AGENTS.md).",
                    )
                )
    return out


# Struct-layout parity: ordered (type, name) field lists must match between the
# canonical `GenRootKernelParams` in src/core/shared/pcg_shared.h and its host
# mirror in src/core/backend/metal_trace_backend.mm. Field order/type/name drift
# in either file silently breaks the MSL-shader ↔ host binding — sizeof static
# asserts only catch size deltas, not same-size reorders.
#
# Regex approach (matches the existing check style — no AST): scan for the
# canonical struct block, then extract one `<type> <name>;` per line inside it.
# `GenRootKernelParams` is intentionally simple (POD, single-declaration lines,
# no nested structs / macros / bitfields) so this survives; if the struct
# complexifies later, harden the extractor rather than swap to a full parser.
STRUCT_FIELD_RE = re.compile(
    r"^\s*(?P<type>[A-Za-z_][A-Za-z0-9_:<>\s]*?)\s+(?P<name>[A-Za-z_][A-Za-z0-9_]*)\s*(?:=[^;]+)?;\s*$"
)

STRUCT_LAYOUT_PAIRS: list[tuple[str, Path, Path]] = [
    (
        "GenRootKernelParams",
        SRC / "core" / "shared" / "pcg_shared.h",
        SRC / "core" / "backend" / "metal_trace_backend.mm",
    ),
]


def _extract_struct_fields(path: Path, struct_name: str) -> tuple[list[tuple[str, str]], int]:
    """Return (ordered [(type, name)], line where the struct opens) — or ([], -1)
    if the struct isn't found. Uses the comment-stripped text so field lines
    inside comments do not pollute the list; strings inside the struct body are
    unlikely for a POD, so the comment stripper alone is sufficient.
    """
    text = path.read_text(encoding="utf-8")
    stripped = strip_comments(text)
    open_re = re.compile(r"\bstruct\s+" + re.escape(struct_name) + r"\s*\{")
    m = open_re.search(stripped)
    if not m:
        return [], -1
    open_line = stripped.count("\n", 0, m.start()) + 1
    # Walk braces from the opening `{` to find the matching close.
    body_start = m.end()
    depth = 1
    i = body_start
    while i < len(stripped) and depth > 0:
        c = stripped[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                break
        i += 1
    if depth != 0:
        return [], open_line
    body = stripped[body_start:i]
    fields: list[tuple[str, str]] = []
    for raw in body.splitlines():
        line = raw.strip()
        if not line or line.startswith("//") or line.startswith("#"):
            continue
        fm = STRUCT_FIELD_RE.match(line)
        if fm:
            type_str = " ".join(fm.group("type").split())  # collapse whitespace
            fields.append((type_str, fm.group("name")))
    return fields, open_line


def check_struct_layout_parity() -> list[Violation]:
    out: list[Violation] = []
    for struct_name, canon_path, mirror_path in STRUCT_LAYOUT_PAIRS:
        canon_fields, canon_line = _extract_struct_fields(canon_path, struct_name)
        mirror_fields, mirror_line = _extract_struct_fields(mirror_path, struct_name)
        if not canon_fields:
            out.append(
                Violation(
                    canon_path,
                    canon_line if canon_line > 0 else 1,
                    "struct-layout-parity",
                    f"canonical struct `{struct_name}` not found in {canon_path.name}",
                )
            )
            continue
        if not mirror_fields:
            out.append(
                Violation(
                    mirror_path,
                    mirror_line if mirror_line > 0 else 1,
                    "struct-layout-parity",
                    f"mirror struct `{struct_name}` not found in {mirror_path.name}",
                )
            )
            continue
        if len(canon_fields) != len(mirror_fields):
            out.append(
                Violation(
                    mirror_path,
                    mirror_line,
                    "struct-layout-parity",
                    f"`{struct_name}` field count differs: canonical={len(canon_fields)} "
                    f"vs mirror={len(mirror_fields)} (canonical @ {canon_path.name}:{canon_line})",
                )
            )
        for idx, (canon, mirror) in enumerate(zip(canon_fields, mirror_fields)):
            if canon != mirror:
                out.append(
                    Violation(
                        mirror_path,
                        mirror_line,
                        "struct-layout-parity",
                        (
                            f"`{struct_name}` field #{idx} differs: canonical=`{canon[0]} {canon[1]}` "
                            f"(@ {canon_path.name}:{canon_line}) vs mirror=`{mirror[0]} {mirror[1]}`"
                        ),
                    )
                )
    return out


# no-config-by-value-copy: ConfigScratch carries an owning heap pointer
# (raypath_color) since task-344 / v4.8. Any by-value copy — copy/direct/list
# initialization, by-value parameter, or later-line assignment `y = x;` between
# two same-type locals — aliases the same heap block and double-frees at Release.
# Route through pointer or `const ConfigScratch&`, and manage lifetime via
# ConfigCreateColorClasses / Release (or ConfigScratchGuard).
#
# v4.12 renamed the guarded type: the struct was removed from the public ABI
# (LUMICE_Config) and demoted to the internal ConfigScratch. The ownership shape
# — and therefore this gate — is unchanged; only the token it binds to moved.
#
# Known limitation: does not cover container-held instances
# (`std::vector<ConfigScratch>` etc.). Codebase audit found no such usage;
# extend the rule if it appears.
#
# Known limitation (code-review-01, round 1): Patterns 1a/1b/1c all require
# the RHS to be a single bare identifier, so a function-call RHS such as
# `ConfigScratch x = SomeFactory();` is not matched. The codebase currently
# avoids this shape (test factories were converted to out-param `Fill*` style
# specifically to sidestep it), but a future by-value-returning factory would
# not be caught — extend Pattern 1a's RHS match to also accept `\w+\(...\)`
# (excluding aggregate-init syntax) if this shape reappears.
# v4.9 (task-host-abi-cpu-caps): LUMICE_ComplexComposition now owns two heap
# pointers (term_ids / term_counts) via LUMICE_CompositionSetClauses, so it
# joins the ban list on the same "aliased owning pointer → double-free"
# grounds as the config struct. Same 4 patterns run for each type.
#
# code-review-01 (round 1, Major) fix: the RHS of Patterns 1a/1b/1c originally
# matched only a bare identifier (`\w+`), so the exact risk this task's own
# issue.md/plan called out — `LUMICE_ComplexComposition rec = cfg.compositions[i];`
# aliasing the owning term_ids/term_counts heap allocation — was invisible to the
# gate. `_RHS_EXPR` below widens the RHS to also accept member (`.field`),
# pointer-member (`->field`), and subscript (`[expr]`) chains so member/subscript
# copy sources are caught too. The (still-open) function-call-RHS limitation
# above is unrelated and unchanged.
GUARDED_OWNING_TYPES = ["ConfigScratch", "LUMICE_ComplexComposition"]

# A bare identifier optionally followed by any number of `.field`, `->field`,
# or `[expr]` accessors — e.g. `cfg`, `cfg.compositions[i]`, `arr[i]->comp`.
_RHS_EXPR = r"\w+(?:\.\w+|->\w+|\[[^\[\]]+\])*"


def _make_owning_type_patterns(type_name: str):
    """Build the (copy_init, direct_init, list_init, by_value_param, decl) regex
    tuple for one owning type. Kept as a factory so each type gets a fresh
    compiled set — the four regexes are identical in shape but bound to the
    specific type token so error messages / self-assignment guards read
    naturally."""
    copy_init = re.compile(r"\b" + type_name + r"\s+(\w+)\s*=\s*(" + _RHS_EXPR + r")\s*;")
    direct_init = re.compile(r"\b" + type_name + r"\s+(\w+)\s*\(\s*(" + _RHS_EXPR + r")\s*\)\s*;")
    list_init = re.compile(r"\b" + type_name + r"\s+(\w+)\s*\{\s*(" + _RHS_EXPR + r")\s*\}\s*;")
    by_value_param = re.compile(r"\b" + type_name + r"\s+(\w+)\s*[,)]")
    decl = re.compile(r"\b" + type_name + r"(\s*[*&]?)\s*(\w+)")
    return copy_init, direct_init, list_init, by_value_param, decl


def _is_pointer_or_ref_decl(match: "re.Match[str]") -> bool:
    return "*" in match.group(1) or "&" in match.group(1)


def check_no_config_by_value_copy() -> list[Violation]:
    out: list[Violation] = []
    for type_name in GUARDED_OWNING_TYPES:
        patterns = _make_owning_type_patterns(type_name)
        for path in cxx_sources(SRC):
            out.extend(_scan_config_copies(path, type_name, patterns))
        test_root = REPO_ROOT / "test"
        if test_root.exists():
            for path in cxx_sources(test_root):
                out.extend(_scan_config_copies(path, type_name, patterns))
    return out


def _scan_config_copies(path: Path, type_name: str, patterns) -> list[Violation]:
    copy_init_re, direct_init_re, list_init_re, by_value_param_re, decl_re = patterns
    out: list[Violation] = []
    # First pass: collect all `<type_name> <name>` value declarations by name.
    # Excludes pointer/reference declarations. Used only for Pattern 3
    # (later-line bare assignment) to keep the check anchored on same-type
    # locals rather than any arbitrary `a = b`.
    value_decls: set[str] = set()
    for _lineno, _orig, code in code_lines(path):
        for m in decl_re.finditer(code):
            if _is_pointer_or_ref_decl(m):
                continue
            value_decls.add(m.group(2))

    for lineno, _orig, code in code_lines(path):
        # Patterns 1a/1b/1c: copy/direct/list initialization from a single
        # existing identifier. All three share the "RHS is one bare
        # identifier" judgement — aggregate init `{}`, `= {}`, `{a, b}`,
        # function call `foo()` are not matched.
        for m in copy_init_re.finditer(code):
            lhs, rhs = m.group(1), m.group(2)
            if lhs == rhs:
                continue
            out.append(
                Violation(
                    path,
                    lineno,
                    "no-config-by-value-copy",
                    f"copy-init `{type_name} {lhs} = {rhs};` aliases the "
                    "owning heap allocation; use a pointer or reference.",
                )
            )
        for m in direct_init_re.finditer(code):
            lhs, rhs = m.group(1), m.group(2)
            if lhs == rhs:
                continue
            out.append(
                Violation(
                    path,
                    lineno,
                    "no-config-by-value-copy",
                    f"direct-init `{type_name} {lhs}({rhs});` aliases the "
                    "owning heap allocation; use a pointer or reference.",
                )
            )
        for m in list_init_re.finditer(code):
            lhs, rhs = m.group(1), m.group(2)
            if lhs == rhs:
                continue
            out.append(
                Violation(
                    path,
                    lineno,
                    "no-config-by-value-copy",
                    f"list-init `{type_name} {lhs}{{{rhs}}};` aliases the "
                    "owning heap allocation; use a pointer or reference.",
                )
            )
        # Pattern 2: by-value function parameter. The `\s+` after the type
        # already excludes `<type>*name` / `<type>&name`
        # (adjacent `*`/`&` binds to the type token with no space). Explicit
        # spaced variants like `<type> * name` or `... & name` still
        # match Pattern 2 as a false positive — the plan accepts this because
        # the codebase uses adjacent `*`/`&` universally and the spaced form
        # would violate the local style anyway.
        for m in by_value_param_re.finditer(code):
            # Guard against matching a value declaration inside a function
            # body (which Patterns 1a/1b/1c already own): parameter positions
            # are directly preceded by `(` or `,` (possibly with whitespace),
            # while local declarations are typically preceded by `{`, `;`, or
            # start-of-line.
            start = m.start()
            prefix = code[:start]
            # Walk backwards past whitespace to find the nearest non-space char.
            j = len(prefix) - 1
            while j >= 0 and prefix[j] in " \t":
                j -= 1
            preceding = prefix[j] if j >= 0 else ""
            if preceding not in ("(", ","):
                continue
            # Skip trivial `<type> x` where x is followed by `[` in
            # e.g. `<type> x[]` — that's an array parameter, not a
            # by-value scalar. The regex ends on `[,)]` so an array param
            # `<type> x[]` would already not match (the `]` is not `,`
            # or `)`), no extra guard needed.
            name = m.group(1)
            out.append(
                Violation(
                    path,
                    lineno,
                    "no-config-by-value-copy",
                    f"by-value parameter `{type_name} {name}` aliases the "
                    "owning heap allocation; use "
                    f"`const {type_name}&` or `{type_name}*`.",
                )
            )
        # Pattern 3: `a = b;` where both `a` and `b` are same-type locals we
        # saw declared in this file. Skips self-assignment. Skips lines that
        # already look like an initialization (would be caught by Pattern 1a).
        if "=" in code and value_decls:
            # Cheap containment prefilter; avoid a Cartesian regex sweep for
            # files with hundreds of unrelated `=` lines.
            for name_lhs in value_decls:
                for name_rhs in value_decls:
                    if name_lhs == name_rhs:
                        continue
                    assign_re = re.compile(
                        r"(?<![*&\w])\b"
                        + re.escape(name_lhs)
                        + r"\s*=\s*"
                        + re.escape(name_rhs)
                        + r"\s*;"
                    )
                    if assign_re.search(code):
                        # Filter out the declaration line itself (would double-
                        # count with Pattern 1a). Detected by checking that
                        # `<type>` does not immediately precede name_lhs
                        # on this line.
                        decl_here = re.compile(
                            r"\b" + type_name + r"\s+" + re.escape(name_lhs) + r"\b"
                        )
                        if decl_here.search(code):
                            continue
                        out.append(
                            Violation(
                                path,
                                lineno,
                                "no-config-by-value-copy",
                                f"assignment `{name_lhs} = {name_rhs};` between two "
                                f"{type_name} locals aliases the owning heap "
                                "allocation; use a pointer/reference.",
                            )
                        )
    return out


# gui-state-field-tier-registration: coverage-union check between the top-level
# fields of `struct GuiState` (src/gui/gui_state.hpp) and the two registries in
# `src/gui/gui_state_tiers.hpp` (`kFieldTierTable` + `kDerivedFieldsExcludeList`).
# This closes the "silently un-governed field" loophole — the whole point of the
# reconcile-foundation geodetics — by failing the build when a GuiState field is
# missing from BOTH tables, is registered in BOTH, or has been removed from the
# struct but is still referenced in a table (stale entry).
#
# Parser scope: `struct GuiState` is much richer than `GenRootKernelParams`
# (nested struct declarations, method bodies, enum decls, array fields with
# aggregate initializers). We can't reuse `_extract_struct_fields`. Instead we
# walk the struct body line-by-line, tracking depth so nested-struct / method
# bodies are ignored, and match top-level field lines with a bespoke regex.
GUI_STATE_HPP = SRC / "gui" / "gui_state.hpp"
GUI_STATE_TIERS_HPP = SRC / "gui" / "gui_state_tiers.hpp"

GUI_FIELD_LINE_RE = re.compile(
    r"^"
    r"\s*"
    r"(?:(?:static|inline|mutable|constexpr|volatile)\s+)*"
    r"[A-Za-z_][\w:<>\s,\*&]*?"
    r"\s"
    r"(?P<name>[A-Za-z_]\w*)"
    r"(?:\s*\[[^\]]*\])?"
    r"\s*(?:=[^;]*|\{[^;]*\})?"
    r"\s*;"
    r"\s*$"
)

GUI_FIELD_SKIP_KEYWORDS_RE = re.compile(
    r"^(struct|enum|class|union|friend|static_assert|template|typedef|using|return)\b"
)


def _extract_gui_state_top_level_fields(path: Path) -> tuple[set[str], int]:
    text = path.read_text(encoding="utf-8")
    stripped = strip_comments(text)
    m = re.search(r"\bstruct\s+GuiState\s*\{", stripped)
    if not m:
        return set(), -1
    open_line = stripped.count("\n", 0, m.start()) + 1
    body_start = m.end()
    depth = 1
    i = body_start
    while i < len(stripped) and depth > 0:
        c = stripped[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                break
        i += 1
    body = stripped[body_start:i]

    fields: set[str] = set()
    nested_depth = 0
    for raw in body.splitlines():
        line = raw.strip()
        opens = line.count("{")
        closes = line.count("}")
        pre_depth = nested_depth
        nested_depth += opens - closes
        # Only lines fully at depth 0 (both before and after) can carry a
        # top-level field. Nested struct/method-body lines are skipped.
        if pre_depth != 0 or nested_depth != 0:
            continue
        if not line or line.startswith("#"):
            continue
        if re.match(r"^(public|private|protected)\s*:", line):
            continue
        if GUI_FIELD_SKIP_KEYWORDS_RE.match(line):
            continue
        # A method declaration/definition has '(' in its declarator (before any
        # '=' default-value token, since a default parameter's '=' can only
        # occur *inside* the already-open param list). A field with a
        # call-style default initializer (`Type foo = SomeFunc();`) has no
        # '(' before its own first '=', so checking only the pre-'=' segment
        # tells the two apart. Residual gap: a field using call-style
        # brace-init with no '=' at all (`Type foo{SomeFunc()};`) is still
        # misclassified as a method; no such field exists in GuiState today
        # (verified: 62/62 fields extracted, zero false positives/negatives).
        declarator = line.split("=", 1)[0]
        if "(" in declarator:
            continue
        fm = GUI_FIELD_LINE_RE.match(line)
        if fm:
            fields.add(fm.group("name"))
    return fields, open_line


TIERS_TABLE_ENTRY_RE = re.compile(
    r'\{\s*"(?P<name>[A-Za-z_]\w*)"\s*,\s*FieldTier::'
)
TIERS_EXCLUDE_ENTRY_RE = re.compile(r'"(?P<name>[A-Za-z_]\w*)"')


def _extract_tier_table_names(path: Path) -> tuple[set[str], set[str], int]:
    text = path.read_text(encoding="utf-8")
    stripped = strip_comments(text)

    def _extract_body(marker: str) -> tuple[str, int]:
        m = re.search(re.escape(marker) + r"\s*\[\s*\]\s*=\s*\{", stripped)
        if not m:
            return "", -1
        open_line = stripped.count("\n", 0, m.start()) + 1
        depth = 1
        i = m.end()
        while i < len(stripped) and depth > 0:
            c = stripped[i]
            if c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    break
            i += 1
        return stripped[m.end():i], open_line

    tier_body, tier_line = _extract_body("kFieldTierTable")
    exclude_body, _ = _extract_body("kDerivedFieldsExcludeList")

    tier_names = {m.group("name") for m in TIERS_TABLE_ENTRY_RE.finditer(tier_body)}
    exclude_names = {m.group("name") for m in TIERS_EXCLUDE_ENTRY_RE.finditer(exclude_body)}
    return tier_names, exclude_names, tier_line


def check_gui_state_field_tier_registration() -> list[Violation]:
    out: list[Violation] = []
    if not GUI_STATE_HPP.exists() or not GUI_STATE_TIERS_HPP.exists():
        return out
    struct_fields, struct_open_line = _extract_gui_state_top_level_fields(GUI_STATE_HPP)
    if not struct_fields:
        out.append(
            Violation(
                GUI_STATE_HPP,
                struct_open_line if struct_open_line > 0 else 1,
                "gui-state-field-tier-registration",
                "could not extract any top-level fields from `struct GuiState` — "
                "the parser likely regressed; investigate before trusting the gate.",
            )
        )
        return out
    tier_names, exclude_names, tiers_open_line = _extract_tier_table_names(GUI_STATE_TIERS_HPP)
    if not tier_names and not exclude_names:
        out.append(
            Violation(
                GUI_STATE_TIERS_HPP,
                tiers_open_line if tiers_open_line > 0 else 1,
                "gui-state-field-tier-registration",
                "kFieldTierTable / kDerivedFieldsExcludeList not found or empty in "
                "gui_state_tiers.hpp; the field-tier registry is missing.",
            )
        )
        return out
    registered = tier_names | exclude_names
    missing = sorted(struct_fields - registered)
    for name in missing:
        out.append(
            Violation(
                GUI_STATE_TIERS_HPP,
                tiers_open_line,
                "gui-state-field-tier-registration",
                f"GuiState field `{name}` is not registered in kFieldTierTable "
                "or kDerivedFieldsExcludeList (src/gui/gui_state_tiers.hpp); "
                "pick a FieldTier or add it to kDerivedFieldsExcludeList "
                "(see doc/gui/gui-state-governance.md).",
            )
        )
    dup = sorted(tier_names & exclude_names)
    for name in dup:
        out.append(
            Violation(
                GUI_STATE_TIERS_HPP,
                tiers_open_line,
                "gui-state-field-tier-registration",
                f"field `{name}` appears in BOTH kFieldTierTable and "
                "kDerivedFieldsExcludeList; a field must be in exactly one.",
            )
        )
    stale = sorted(registered - struct_fields)
    for name in stale:
        out.append(
            Violation(
                GUI_STATE_TIERS_HPP,
                tiers_open_line,
                "gui-state-field-tier-registration",
                f"registered name `{name}` is not a top-level field of "
                "`struct GuiState`; the entry is stale or misspelled.",
            )
        )
    return out


def check_no_msvc_unsafe_builtin() -> list[Violation]:
    out: list[Violation] = []
    for root in (SRC, REPO_ROOT / "test"):
        for path in cxx_sources(root):
            for lineno, _orig, code in code_lines(path):
                if MSVC_UNSAFE_BUILTIN.search(code):
                    out.append(
                        Violation(
                            path,
                            lineno,
                            "no-msvc-unsafe-builtin",
                            "`__builtin_popcount`/`ctz`/`clz` are GCC/Clang-only "
                            "(MSVC reports C3861); use `lumice::PopCount` "
                            "(src/util/bit_utils.hpp) or an equivalent portable helper.",
                        )
                    )
                if match := MSVC_UNSAFE_MATH_MACRO.search(code):
                    out.append(
                        Violation(
                            path,
                            lineno,
                            "no-msvc-unsafe-builtin",
                            f"`{match.group()}` is a non-standard math macro "
                            "(MSVC does not define it by default; C2065); use a local "
                            "`constexpr` constant with the required type/precision, "
                            "not a global `_USE_MATH_DEFINES` switch.",
                        )
                    )
    return out


# `std::vector<Crystal> name;` / `std::vector<Crystal> name(...)` — the leading
# boundary keeps it from matching `std::vector<CrystalConfig>` and friends.
CRYSTAL_VECTOR_DECL = re.compile(r"std::vector\s*<\s*Crystal\s*>\s*&?\s*([A-Za-z_]\w*)")
# Operations that materialise default-constructed elements. `reserve` is
# deliberately absent: it allocates without constructing, which is exactly the
# pattern this check wants people to use.
CRYSTAL_VECTOR_DEFAULT_FILL = ("resize", "assign")


def _paren_inner(tail_after_open_paren: str) -> str:
    """Text between an already-consumed `(` and its depth-matched `)`.

    Tracks nesting depth (rather than a naive first-`)` scan) so a nested
    call inside the argument list — as either the whole sole argument
    (`resize(ComputeCount(w, h))`) or a later argument
    (`v(a.begin(), a.end())`) — does not end the scan early.
    """
    depth = 1
    for i, ch in enumerate(tail_after_open_paren):
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth == 0:
                return tail_after_open_paren[:i]
    return tail_after_open_paren


def _has_top_level_comma(inner: str) -> bool:
    """True if `inner` (already extracted via `_paren_inner`) has a comma at
    its own nesting depth 0 — i.e. a real second argument, not one belonging
    to a nested call that is itself a single argument.
    """
    depth = 0
    for ch in inner:
        if ch in "([":
            depth += 1
        elif ch in ")]":
            depth -= 1
        elif ch == "," and depth == 0:
            return True
    return False


def check_no_default_constructed_crystal_slots() -> list[Violation]:
    """Flag `std::vector<Crystal>` sites that materialise default-constructed
    elements (single-argument `resize`/`assign`, count-ctor, no-arg
    `emplace_back()`).

    Scope: text-matches direct `std::vector<Crystal> name` declarations only —
    type aliases (`using CrystalVec = std::vector<Crystal>;`) and indirect
    holders (a `std::vector<Crystal>` wrapped in a struct member and exposed
    elsewhere) are not recognised and can bypass this check undetected.

    Any `resize()`/`push_back`-based reshape of a `std::vector<Crystal>` is
    rejected wholesale, even a hypothetical safe `resize()` immediately
    followed by a loop that fills every new index — the win of one uniform,
    mechanically-verifiable rule (no case-by-case safety proof required) is
    judged worth that false-positive rate; push_back/emplace_back(args...) is
    the one sanctioned shape.
    """
    out: list[Violation] = []
    for path in cxx_sources(SRC):
        lines = list(code_lines(path))
        names: set[str] = set()
        for _lineno, _orig, code in lines:
            for m in CRYSTAL_VECTOR_DECL.finditer(code):
                names.add(m.group(1))
        if not names:
            continue
        # A count-ctor on the declaration line itself: `std::vector<Crystal> v(n);`
        # is the same hazard spelled differently. Excluded as safe: `v(a, b)`
        # (iterator range — comma present); `v(other)` where `other` is another
        # known `std::vector<Crystal>` name (copy-ctor); and any argument
        # containing whitespace, which is either an expression (`v(w * h)`,
        # conservatively treated as out of scope for this text-only check) or,
        # critically, a `type name` pair — because at this parsing depth a
        # function *declaration* (`std::vector<Crystal> Build(int n);`) is
        # indistinguishable from a variable declaration, and only the real
        # count-ctor's argument is guaranteed to be whitespace-free.
        for lineno, _orig, code in lines:
            for m in CRYSTAL_VECTOR_DECL.finditer(code):
                tail = code[m.end():].lstrip()
                if tail.startswith("(") and not tail.startswith("()"):
                    inner = _paren_inner(tail[1:]).strip()
                    if (
                        inner
                        and not _has_top_level_comma(inner)
                        and not re.search(r"\s", inner)
                        and inner not in names
                    ):
                        out.append(
                            Violation(
                                path,
                                lineno,
                                "no-default-constructed-crystal-slots",
                                f"`{m.group(1)}` is sized by a count-ctor, which fills it with "
                                "default-constructed Crystals (face_cnt == 0, no polygon faces). "
                                "Reserve and push_back real crystals instead, so size == populated.",
                            )
                        )
        # Same "no comma == hazard" rule as the count-ctor check above:
        # `resize(n, value)` / `assign(n, value)` / `assign(first, last)` fill
        # with real values and are safe; only the single-argument forms
        # (`resize(n)`; `assign(n)` isn't even valid C++, but a stray
        # single-argument call is still worth flagging) materialise defaults.
        # No whitespace-based exclusion here (unlike the count-ctor branch
        # above): a `name.resize(...)` call can never be mistaken for a
        # function declaration, so an expression argument (`resize(w * h)`)
        # is still the real hazard and must stay flagged.
        for lineno, _orig, code in lines:
            for name in names:
                for op in CRYSTAL_VECTOR_DEFAULT_FILL:
                    m = re.search(rf"\b{re.escape(name)}\s*\.\s*{op}\s*\(", code)
                    if not m:
                        continue
                    inner = _paren_inner(code[m.end():])
                    if inner.strip() and not _has_top_level_comma(inner):
                        out.append(
                            Violation(
                                path,
                                lineno,
                                "no-default-constructed-crystal-slots",
                                f"`{name}.{op}(...)` fills the vector with default-constructed "
                                "Crystals (face_cnt == 0, no polygon faces, fn_period_ == -1). "
                                "A consumer cannot distinguish those slots from a legitimately "
                                "empty crystal. Reserve and push_back real crystals instead.",
                            )
                        )
                if re.search(rf"\b{re.escape(name)}\s*\.\s*emplace_back\s*\(\s*\)", code):
                    out.append(
                        Violation(
                            path,
                            lineno,
                            "no-default-constructed-crystal-slots",
                            f"`{name}.emplace_back()` appends a default-constructed Crystal. "
                            "Pass the crystal to append, or push_back one built by a factory.",
                        )
                    )
    return out


TEST_SH = REPO_ROOT / "scripts" / "test.sh"
REGEN_GUI_TEST_REFS_PY = REPO_ROOT / "scripts" / "regen_gui_test_refs.py"
GATE_PY = REPO_ROOT / "scripts" / "local_throughput_gate.py"

_TEST_SH_CORRECTNESS_FILTER = re.compile(r'GUI_TEST_BIN"\s+--fixed-dt\s+--filter\s+"([^"]+)"')
# The real-timing invocation has no --fixed-dt between the binary and --filter, so
# this pattern matches that line and cannot match the correctness-pool one.
_TEST_SH_REALTIME_FILTER = re.compile(r'GUI_TEST_BIN"\s+--filter\s+"([^"]+)"')
_GATE_REALTIME_FILTER = re.compile(r'GUI_REALTIMING_FILTER\s*=\s*\(\s*((?:"[^"]*"\s*)+)\)', re.DOTALL)
# Matches SUITE_FILTER_EXPR's value however it is broken across adjacent string-literal lines
# (Python concatenates those at parse time); DOTALL lets the group span the newline between them.
_REGEN_SUITE_FILTER_EXPR = re.compile(
    r'SUITE_FILTER_EXPR\s*=\s*\(\s*((?:"[^"]*"\s*)+)\)', re.DOTALL
)
_QUOTED_STRING = re.compile(r'"([^"]*)"')


def check_gui_test_suite_args_sync() -> list[Violation]:
    """Text/regex-only on both sides (never imports regen_gui_test_refs.py): that module pulls
    in numpy/PIL, and an unguarded import here would let a failure in it take down every other
    check_policies.py check along with this one — see git history for the exec_module attempt
    this replaced."""
    out: list[Violation] = []
    if not TEST_SH.exists() or not REGEN_GUI_TEST_REFS_PY.exists():
        return out

    test_sh_text = TEST_SH.read_text(encoding="utf-8")
    m = _TEST_SH_CORRECTNESS_FILTER.search(test_sh_text)
    if not m:
        out.append(
            Violation(
                TEST_SH,
                1,
                "gui-test-suite-args-sync",
                "could not locate the gui_test correctness-pool `--filter` invocation "
                "(expected `\"$GUI_TEST_BIN\" --fixed-dt --filter \"...\"`); update this "
                "check's pattern alongside any test.sh restructuring.",
            )
        )
        return out
    test_sh_filter = m.group(1)

    regen_text = REGEN_GUI_TEST_REFS_PY.read_text(encoding="utf-8")
    m2 = _REGEN_SUITE_FILTER_EXPR.search(regen_text)
    if not m2:
        out.append(
            Violation(
                REGEN_GUI_TEST_REFS_PY,
                1,
                "gui-test-suite-args-sync",
                "could not locate SUITE_FILTER_EXPR's value (expected "
                '`SUITE_FILTER_EXPR = ("..." "...")`); update this check\'s pattern '
                "alongside any SUITE_FILTER_EXPR restructuring.",
            )
        )
        return out
    regen_filter = "".join(_QUOTED_STRING.findall(m2.group(1)))
    lineno = regen_text.count("\n", 0, m2.start()) + 1

    if test_sh_filter != regen_filter:
        out.append(
            Violation(
                REGEN_GUI_TEST_REFS_PY,
                lineno,
                "gui-test-suite-args-sync",
                f"SUITE_FILTER_EXPR ({regen_filter!r}) no longer matches "
                f"scripts/test.sh's gui_test correctness-pool `--filter` "
                f"({test_sh_filter!r}); update SUITE_FILTER_EXPR so reference calibration "
                "keeps running under the same condition CI actually asserts under.",
            )
        )

    # Third literal of the same family: test.sh's real-timing pool filter and the
    # throughput gate's GUI_REALTIMING_FILTER must stay byte-identical, or the gate
    # nightly measures a different pool than the one the build/CI contract names.
    m3 = _TEST_SH_REALTIME_FILTER.search(test_sh_text)
    if not m3:
        out.append(
            Violation(
                TEST_SH,
                1,
                "gui-test-suite-args-sync",
                "could not locate the gui_test real-timing-pool `--filter` invocation "
                "(expected `\"$GUI_TEST_BIN\" --filter \"...\"` without --fixed-dt); update this "
                "check's pattern alongside any test.sh restructuring.",
            )
        )
        return out
    # Preserve the former shell preflight's nonidentical-pools guard here,
    # without making test.sh parse its own invocation literals at runtime.
    if test_sh_filter == m3.group(1):
        out.append(
            Violation(
                TEST_SH,
                test_sh_text.count("\n", 0, m3.start()) + 1,
                "gui-test-suite-args-sync",
                "correctness and real-timing pool filters must differ; identical "
                "filters would execute the same selection under incompatible timing modes.",
            )
        )
    if not GATE_PY.exists():
        return out
    gate_text = GATE_PY.read_text(encoding="utf-8")
    m4 = _GATE_REALTIME_FILTER.search(gate_text)
    if not m4:
        out.append(
            Violation(
                GATE_PY,
                1,
                "gui-test-suite-args-sync",
                "could not locate GUI_REALTIMING_FILTER's value (expected "
                '`GUI_REALTIMING_FILTER = ("..." "...")`); update this check\'s pattern '
                "alongside any local_throughput_gate.py restructuring.",
            )
        )
        return out
    gate_filter = "".join(_QUOTED_STRING.findall(m4.group(1)))
    if m3.group(1) != gate_filter:
        out.append(
            Violation(
                GATE_PY,
                gate_text.count("\n", 0, m4.start()) + 1,
                "gui-test-suite-args-sync",
                f"GUI_REALTIMING_FILTER ({gate_filter!r}) no longer matches "
                f"scripts/test.sh's gui_test real-timing-pool `--filter` "
                f"({m3.group(1)!r}); the throughput gate must drive the same pool "
                "test.sh names — update the copy that is out of date.",
            )
        )
    return out


def check_no_bare_print() -> list[Violation]:
    """No raw stdio/iostream output under src/ — logging goes through spdlog.

    A bare print bypasses the unified sinks, the level filter and the format, so
    it is invisible in exactly the places a user looks: the GUI log panel, the
    file sink they enabled, and — on Windows, where the GUI calls FreeConsole()
    unless a diagnostic flag was passed — anywhere at all.

    Scope note: `test/` is not scanned. Test binaries are their own harness and
    several of their lines are parsed contracts (regen_gui_test_refs.py reads the
    `[<group>] <tag>: PSNR=... dB` line out of gui_test's stderr). Nothing there
    is a logging bypass, because there is no app logger to bypass.

    Honest limitation: device-side printf inside a CUDA kernel is a legitimate
    debugging tool. This rule does not stop you from adding one while you work —
    it stops one from landing. That is the intended trade, not an oversight.

    Known gap: strip_comments() blanks comments but preserves string literals, so
    a literal containing e.g. `printf(` would be flagged. No such literal exists
    today; if one appears, prefer rewording it over weakening the pattern.
    """
    out: list[Violation] = []
    # Not cxx_sources(): that helper is bound to CXX_SUFFIXES, which excludes
    # .cu/.metal. Walking here is deliberate, not an oversight — see the
    # PRINT_SCAN_SUFFIXES note above for why the set stays separate.
    for path in sorted(SRC.rglob("*")):
        if path.suffix not in PRINT_SCAN_SUFFIXES or not path.is_file():
            continue
        if path in BARE_PRINT_ALLOWED:
            continue
        for lineno, _orig, code in code_lines(path):
            if BARE_PRINT_CALL.search(code) or BARE_PRINT_STREAM.search(code):
                out.append(
                    Violation(
                        path,
                        lineno,
                        "no-bare-print",
                        "raw stdio/iostream output bypasses the logger's sinks, level "
                        "filter and format. Use ILOG_* (core/server) or GUI_LOG_* (gui); "
                        "for an unrecoverable-invariant trap use lumice::FatalAbort "
                        "(util/fatal.hpp). See AGENTS.md.",
                    )
                )
    return out


# --- msvc-string-literal-limit ----------------------------------------------
#
# MSVC caps one string literal at 16384 bytes and reports C2026 past it. GCC,
# Clang and VS 2026 accept more, so a literal that grows over the line compiles
# everywhere a developer looks and fails only on the leg that ships Windows
# binaries — where it stops a release rather than a commit. The number is the
# observed C2026 trigger point, not a style budget.
MSVC_STRING_LITERAL_LIMIT = 16384

# R"delim( ... )delim" with the delimiter back-referenced, so the closing marker
# must match the opening one. Non-greedy body + DOTALL: a literal spans lines,
# and the first matching close terminator ends it.
#
# Known gaps, stated rather than papered over (the checker is the rule):
#   - the delimiter charset is [A-Za-z0-9_]; C++ allows a few punctuation
#     characters there that this pattern would not match.
#   - a literal produced by macro expansion or by the preprocessor's # operator
#     is not visible to a source-text scan at all.
#   - `R"` appearing inside a line comment or inside another string is read as a
#     literal opener. That direction fails toward a false positive, which someone
#     investigates; the misses above fail toward green, which nobody does.
#   - the body is measured after the file has been decoded with
#     errors="replace", the reading style every scanning check in this file uses.
#     A byte sequence that is not valid UTF-8 becomes U+FFFD and re-encodes to
#     three bytes, so a file carrying one would be measured against a count that
#     is not its size on disk. Left as is rather than special-cased here: the
#     divergence is shared with the other checks, and pinning it in one of them
#     would leave the others reading differently from their sibling.
RAW_STRING_LITERAL = re.compile(r'R"([A-Za-z0-9_]{0,16})\((.*?)\)\1"', re.DOTALL)


def check_msvc_string_literal_limit() -> list[Violation]:
    """No raw string literal under src/ may exceed MSVC's 16384-byte cap.

    Deliberately reads the RAW file text, not code_lines()/strip_comments().
    code_lines() is line-oriented and a literal spans hundreds of lines, so there
    is nothing for it to measure. strip_comments() is length-preserving, so it
    would not distort the byte count directly — the harm is one step removed and
    worse: it does not parse raw strings, so a body carrying an odd number of `"`
    characters desyncs its state machine, and a `//` after that point is blanked
    as if it were a comment. Blank the closing `)delim"` and the literal is not
    found at all, which reports as clean.

    Reported at the literal's OPENING line — the line a reader has to go edit.
    MSVC instead reports the line where its own buffer ran out, deep inside the
    literal, which is why the two line numbers do not agree.
    """
    out: list[Violation] = []
    # Same walk shape as check_no_bare_print(), for the same reason: cxx_sources()
    # is bound to CXX_SUFFIXES and would skip .cu/.metal. Not factored into a
    # shared helper at two call sites — see the PRINT_SCAN_SUFFIXES note.
    for path in sorted(SRC.rglob("*")):
        if path.suffix not in PRINT_SCAN_SUFFIXES or not path.is_file():
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for match in RAW_STRING_LITERAL.finditer(text):
            size = len(match.group(2).encode("utf-8"))
            if size <= MSVC_STRING_LITERAL_LIMIT:
                continue
            lineno = text.count("\n", 0, match.start()) + 1
            out.append(
                Violation(
                    path,
                    lineno,
                    "msvc-string-literal-limit",
                    f"raw string literal body is {size} bytes, over MSVC's "
                    f"{MSVC_STRING_LITERAL_LIMIT}-byte cap for a single literal "
                    "(C2026: string too big, trailing characters truncated). Split it "
                    'into adjacent literals — `)delim"` on one line, `R"delim(` on the '
                    "next — which the compiler concatenates back into the identical "
                    "bytes. src/gui/preview_renderer.cpp carries a worked example.",
                )
            )
    return out


# --- user-defaults-single-write-path ---------------------------------------
#
# The personal-defaults override file has exactly one writer, and the rule exists
# because it once had two. Moving the defaults panel to the copy model changed the
# callers and copied the implementation; the superseded read-mutate-write wrappers
# stayed behind, unreachable from production and still carrying their own "this is
# the only place that turns a … into a written key" comment. Nothing failed, so
# nothing surfaced it — the contracts they claimed to protect were simply no longer
# being asserted about the code that runs.
USER_DEFAULTS_STORE_HPP = SRC / "gui" / "user_defaults.hpp"
USER_DEFAULTS_STORE_CPP = SRC / "gui" / "user_defaults.cpp"
# Both files, not just the .cpp: the constant is DEFINED in the header
# (user_defaults.hpp's kUserDefaultsFileName), so exempting only the .cpp would make
# the rule fail on a clean tree.
USER_DEFAULTS_FILENAME_OWNERS = frozenset({USER_DEFAULTS_STORE_HPP, USER_DEFAULTS_STORE_CPP})
USER_DEFAULTS_WRITE_CALL = re.compile(r"\bWriteUserDefaultsFile\s*\(")
# The declaration in the header and the definition in the .cpp, told apart from a
# call by the leading return type. This assumes both stay on one line and start with
# a bare `bool`: adding `[[nodiscard]]`/`static`, or breaking the return type onto its
# own line, makes the signature look like a call and the check fire on a clean tree.
# Change the signature, change this regex — and re-run the red probe both ways.
USER_DEFAULTS_WRITE_SIGNATURE = re.compile(r"^\s*bool\s+WriteUserDefaultsFile\s*\(")
USER_DEFAULTS_FILENAME_SYMBOL = re.compile(r"\bkUserDefaultsFileName\b")


def check_user_defaults_single_write_path() -> list[Violation]:
    """The override file has ONE writer under src/, reached through ONE wrapper.

    Two sub-checks, deliberately one registered rule because they are two faces of
    the same policy ("there is one write path"), each emitting its own wording so a
    violation is still attributable:

      A  — WriteUserDefaultsFile() is called from exactly one place in src/
           (defaults_diff.cpp's WriteActiveOverlayDoc). Signature lines are not
           calls and are excluded.
      A' — kUserDefaultsFileName is referenced only by the store itself
           (user_defaults.hpp defines it, user_defaults.cpp reads and writes
           through it). Composing that filename anywhere else is how a second
           writer would be opened WITHOUT going through the wrapper, which A alone
           cannot see.

    WHAT THIS RULE DOES NOT CLAIM. Both halves are plain regex over comment-stripped
    lines, the same instrument as no-bare-print, so neither can see: a call reached
    through a function pointer or std::function; a path built from a hand-written
    "user_defaults.json" literal or an assembled/macro-pasted one that never names
    the constant; or a writer opened outside src/ (test/ deliberately has several —
    the harness seeds override files directly). The rule stops someone from casually
    adding a second writer. It is NOT evidence that no second write path exists, and
    reading a green run as that would be the same mistake the deleted wrappers were:
    a claim of uniqueness that nothing checked.
    """
    out: list[Violation] = []

    call_sites: list[tuple[Path, int]] = []
    signature_sites: list[tuple[Path, int]] = []
    for path in cxx_sources(SRC):
        for lineno, _orig, code in code_lines(path):
            if not USER_DEFAULTS_WRITE_CALL.search(code):
                continue
            if USER_DEFAULTS_WRITE_SIGNATURE.match(code):
                signature_sites.append((path, lineno))
                continue
            call_sites.append((path, lineno))

    if len(call_sites) != 1:
        if call_sites:
            message = (
                f"WriteUserDefaultsFile() must have exactly ONE caller under src/ "
                f"(defaults_diff.cpp's WriteActiveOverlayDoc); found {len(call_sites)}. "
                "A second writer is a second answer to 'what did the user save' — commit "
                "the whole document through WriteActiveOverlayDoc instead. See AGENTS.md."
            )
        else:
            # Anchored on the signature, so say so: the line being pointed at is the
            # declaration/definition, not an offending call. Without this wording the
            # message reads as "this signature is the violation".
            message = (
                "WriteUserDefaultsFile() has NO caller under src/ — the one write path "
                "(defaults_diff.cpp's WriteActiveOverlayDoc) is gone, so nothing commits "
                "the user's defaults any more. This line is the signature the check "
                "anchored on, not the fault. See AGENTS.md."
            )
        # Nothing to point at when the count is zero, so anchor on the definition
        # rather than dropping the diagnostic.
        anchors = call_sites or signature_sites
        for path, lineno in anchors:
            out.append(Violation(path, lineno, "user-defaults-single-write-path", message))

    for path in cxx_sources(SRC):
        if path in USER_DEFAULTS_FILENAME_OWNERS:
            continue
        for lineno, _orig, code in code_lines(path):
            if USER_DEFAULTS_FILENAME_SYMBOL.search(code):
                out.append(
                    Violation(
                        path,
                        lineno,
                        "user-defaults-single-write-path",
                        "kUserDefaultsFileName belongs to the store (src/gui/user_defaults.*). "
                        "Naming it elsewhere means composing the override file's path outside the "
                        "one function that owns reading and writing it — route through "
                        "ReadActiveOverlayDoc / WriteActiveOverlayDoc. See AGENTS.md.",
                    )
                )
    return out


# --- pytest-invocation-marker ----------------------------------------------
#
# `pyproject.toml`'s `addopts = ["-m", "not slow"]` pins a bare `pytest` to the
# fast subset. Any invocation that names a `.py` target but passes no `-m` of
# its own therefore runs under "not slow" — and if every test in that file is
# slow-marked, it collects ZERO tests. That is silent (exit 0) from a doc recipe
# and a hard ctest FAILURE (exit 5) from an `add_test`. Both have already
# happened once each (5164fd26 for test/CMakeLists.txt, 7fbe01d7 for the two
# CUDA parity recipes in doc/), and both were caught by a person who happened to
# run the thing, not by a gate.
#
# CHOSEN CRITERION — syntactic, not semantic. The rule is "a pytest invocation
# that names a `.py` target must also pass its own `-m`", NOT "the named target
# must not be fully deselected by addopts". The semantic form is closer to the
# real failure, but it would need this checker to read arbitrary `.py` files for
# `@pytest.mark.slow` decorators, and it degenerates on any file that mixes
# slow and non-slow tests (whether the run collects zero then depends on which
# tests exist, which is not statically decidable). Per AGENTS.md's discipline for
# check_new_refs.py — *the checker is the rule, not an approximation of it* — the
# syntactic form is written down here as the rule itself, with its misses stated:
#
#   MISS 1 — a target given as a DIRECTORY (or no target at all) is never
#   flagged, even if that whole directory is slow-only. No such call site exists
#   in the repo today; accepted, not overlooked.
#   MISS 2 — launcher forms other than those in PYTEST_TOKEN_RE below.
#   MISS 3 — Markdown outside a ``` fence, and `~~~` fences (see the scanner).
#   MISS 4 — a backslash continuation with no whitespace on either side of the
#   break. `_join_line_continuations` folds those exactly as a shell does, i.e.
#   by concatenation with no separator (`echo foo\<nl>bar` prints `foobar` —
#   verified, not assumed), so `pytest\<nl>foo.py` folds to `pytestfoo.py` and
#   the token regex correctly does not match. That is not a real invocation
#   being missed: the shell would run `pytestfoo.py`, which does not exist. The
#   fold is faithful to the language being read, and the input it "misses" is
#   already broken. Do NOT "fix" this by joining with a space — that would
#   deviate from shell semantics and split genuinely contiguous tokens.
#   MISS 5 — that fold is bash's, and it is applied to every fenced block
#   regardless of the fence's language tag. Fences are still SCANNED whatever
#   the dialect (the Windows recipe in doc/testing/gpu-remote-cuda-build-testing.md is
#   inside a ```bat fence and is checked); only the CONTINUATION syntax is
#   assumed to be bash's trailing `\`. cmd/bat continues a line with `^` and
#   PowerShell with a backtick, so a recipe that folds `-m` onto a `^`- or
#   backtick-continued line reads to this scanner as two separate lines and the
#   `.py` line alone looks marker-less — a false positive; the mirror case, a
#   Windows path argument ending in `\` at a line break, would be folded when
#   the dialect would not have folded it. Neither is live: the repo's six
#   non-bash fences (2 bat, 4 powershell) put their pytest calls on one
#   physical line. Stated rather than left to be discovered, per the same
#   discipline as MISS 1.
#
# FALSE POSITIVE surface: a legitimate bare invocation whose target is NOT
# slow-marked. Two exist, both listed by name in
# PYTEST_INVOCATION_MARKER_ALLOWED below.
PYTEST_INVOCATION_RULE = "pytest-invocation-marker"

# The launcher spellings actually observed in this repo: bare `pytest`, the legacy
# `${PYTEST_EXECUTABLE}`, CMake's `"${Python3_EXECUTABLE}" -m pytest`, and
# `python -m pytest` (including the Windows `C:\...\python.exe -m pytest` form).
#
# Known gap, stated rather than discovered later: this list is OBSERVED, not
# exhaustive. A wrapper form — `poetry run pytest`, `uv run pytest`, `tox`, a
# shell alias — is silently NOT scanned, and no amount of green from the
# whole-tree run can surface that, because a false negative is by construction
# indistinguishable from a clean tree. Extend the alternation when a new
# launcher lands.
#
# `\s*` (not `\s+`) after `-m`: CPython accepts the fused short option, so
# `python -mpytest` launches pytest just like `python -m pytest`. Requiring
# whitespace left that spelling matching NO alternative at all — `\bpytest\b`
# cannot match inside `-mpytest` either, because the preceding `m` is a word
# char and kills the boundary — i.e. the call site was not scanned rather than
# scanned-and-cleared. Widening here cannot over-match: the branch still
# demands the literal `pytest` right after `-m`, so `-mslow` and friends are
# not launchers and fall through to the other alternatives.
PYTEST_TOKEN_RE = re.compile(
    r'"?\$\{Python3_EXECUTABLE\}"?\s+-m\s*pytest\b'
    r"|\bpytest\b"
    r"|\$\{PYTEST_EXECUTABLE\}"
    r"|\bpython[\w.]*\s+-m\s*pytest\b"
)
# Brace expansion (`test_cuda_{exit_seam,filter}_parity.py`) needs no expanding:
# the literal already ends in `.py`.
PY_PATH_RE = re.compile(r"\.py\b")
# `\B` before the dash keeps this off long options — `--max-fail` contains `-m`
# but has a word char after it, so the trailing `\b` rejects it anyway; the two
# guards together mean only a standalone `-m` counts.
#
# Stated boundary, verified rather than assumed: the trailing `\b` also rejects
# the FUSED marker spelling, so `pytest -mslow x.py` reads as "no marker" and is
# flagged even though pytest itself accepts it. That is the rule as written, not
# an oversight to fix in passing — accepting `-m<value>` would LOOSEN what the
# gate rejects, which is a policy decision of its own rather than cleanup. It
# costs nothing today: no call site in the repo spells it that way, and the
# failure mode is a visible red on a compliant call, not a silent miss (contrast
# the fused *launcher* form above, which was silent and is why that one was
# widened).
MARKER_FLAG_RE = re.compile(r"\B-m\b")

# Files exempt as whole files, same granularity as BARE_PRINT_ALLOWED. Both drive
# a target that is deliberately NOT slow-marked (each target's docstring says so),
# so their bare invocation is correct. Known cost of file-level granularity: a
# second, non-compliant pytest call added to either script later would also be
# waved through. Each has carried exactly one pytest call since it was written;
# that risk is the same size as the two exemption lists already in this file.
PYTEST_INVOCATION_MARKER_ALLOWED = frozenset(
    {
        REPO_ROOT / "scripts" / "verify_crash_sentinel_detection_power.sh",
        REPO_ROOT / "scripts" / "verify_pyramid_crash_sentinel_detection_power.sh",
    }
)

# Scan roots. Bound to names (not inlined) so the fixture net can retarget them
# at a tmp tree. A path that does not exist is skipped silently — a rename of one
# of these anchors would retire that third of the rule without a word, which is
# the one gap here that a reader should know is not covered by the green run.
PYTEST_SCAN_CMAKE = REPO_ROOT / "test" / "CMakeLists.txt"
PYTEST_SCAN_SHELL_DIR = REPO_ROOT / "scripts"
PYTEST_SCAN_MD_DIRS = (REPO_ROOT / "doc",)
PYTEST_SCAN_MD_FILES = (REPO_ROOT / "AGENTS.md",)

ADD_TEST_OPEN_RE = re.compile(r"\badd_test\s*\(")
# Tolerates leading whitespace: doc/ indents its fences under list items.
MD_FENCE_RE = re.compile(r"^\s*```")

_PYTEST_INVOCATION_MESSAGE = (
    "pytest invocation names a `.py` target but passes no `-m` of its own, so it "
    "inherits pyproject.toml's `addopts = [\"-m\", \"not slow\"]`. If every test in "
    "that file is slow-marked it collects ZERO tests — silently (exit 0) from a "
    "script or doc, or as a ctest FAILURE (exit 5) from an add_test. Pass an "
    "explicit `-m` (e.g. `-m slow`, or `-m ''` for everything). If the target is "
    "genuinely not slow-marked, add the file to PYTEST_INVOCATION_MARKER_ALLOWED."
)


def _join_line_continuations(text: str) -> list[tuple[int, str]]:
    """Fold backslash-continued physical lines into one logical line each.

    Returns (1-based line number where the logical line STARTS, joined text).
    Shell scripts and fenced doc recipes both break long pytest command lines
    this way, and the `-m` regularly lands on a different physical line than the
    `.py` target — judging either line alone would be wrong in both directions.

    The join is deliberately separator-free, matching the shell: a backslash
    continuation is removed outright, so `echo foo\\<nl>bar` prints `foobar`.
    Joining with a space instead would read a language nobody writes — it would
    split contiguous tokens the shell keeps together. The consequence is MISS 4
    (see the rule header): a continuation with no surrounding whitespace folds
    into a different token, which the regexes then correctly decline to match,
    because the command it describes is itself broken.
    """
    lines = text.splitlines()
    out: list[tuple[int, str]] = []
    i, n = 0, len(lines)
    while i < n:
        start = i + 1
        buf: list[str] = []
        while True:
            stripped = lines[i].rstrip()
            if stripped.endswith("\\") and i + 1 < n:
                buf.append(stripped[:-1])
                i += 1
                continue
            buf.append(lines[i])
            break
        out.append((start, "".join(buf)))
        i += 1
    return out


def _pytest_invocation_offenders(span: str) -> list[str]:
    """The offending invocation slices inside `span` (empty list == clean).

    A span may hold more than one invocation (`pytest a.py && pytest -m slow
    b.py`), so each pytest token owns the text up to the NEXT token rather than
    the whole span — otherwise one compliant call would launder a bad one.

    The `-m` search starts AFTER the token for a second reason, and this one is
    load-bearing rather than a nicety: the `python3 -m pytest` launcher form
    contains a literal `-m`. Searching the whole span would read that as "the
    caller passed a marker" and wave through exactly the doc recipe that this
    rule exists to catch (the pre-7fbe01d7 CUDA parity battery).
    """
    tokens = list(PYTEST_TOKEN_RE.finditer(span))
    out: list[str] = []
    for idx, token in enumerate(tokens):
        end = tokens[idx + 1].start() if idx + 1 < len(tokens) else len(span)
        args = span[token.end():end]
        if PY_PATH_RE.search(args) and not MARKER_FLAG_RE.search(args):
            out.append(span[token.start():end].strip())
    return out


def _pytest_violations(path: Path, lineno: int, span: str) -> list[Violation]:
    """One Violation per offending invocation in `span`, all anchored at `lineno`.

    The three scanners differ only in how they carve a span out of their file and
    which line they anchor it to; from here on they are identical, so the tail is
    written once. The offender slice is deliberately not put in the message: it
    would make the text vary by call site, and the rule's fix is the same
    sentence every time.
    """
    return [
        Violation(path, lineno, PYTEST_INVOCATION_RULE, _PYTEST_INVOCATION_MESSAGE)
        for _offender in _pytest_invocation_offenders(span)
    ]


def _scan_cmake_pytest_invocations() -> list[Violation]:
    """`add_test(...)` blocks in test/CMakeLists.txt.

    The command is spread over several lines inside one paren-balanced block, so
    the block — not the line — is the unit, extracted with the same depth match
    _paren_inner() already does for the crystal-slots check.
    """
    path = PYTEST_SCAN_CMAKE
    if not path.is_file():
        return []
    text = path.read_text(encoding="utf-8", errors="replace")
    out: list[Violation] = []
    for m in ADD_TEST_OPEN_RE.finditer(text):
        block = _paren_inner(text[m.end():])
        if not PYTEST_TOKEN_RE.search(block):
            continue
        lineno = text.count("\n", 0, m.start()) + 1
        out.extend(_pytest_violations(path, lineno, block))
    return out


def _scan_shell_pytest_invocations() -> list[Violation]:
    """`scripts/*.sh`, non-recursively — which is the literal scope, and which
    keeps scripts/hooks/ out without needing an exclusion.
    """
    out: list[Violation] = []
    if not PYTEST_SCAN_SHELL_DIR.is_dir():
        return out
    for path in sorted(PYTEST_SCAN_SHELL_DIR.glob("*.sh")):
        if path in PYTEST_INVOCATION_MARKER_ALLOWED:
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for lineno, logical in _join_line_continuations(text):
            out.extend(_pytest_violations(path, lineno, logical))
    return out


def _fenced_blocks(path: Path, text: str) -> list[tuple[int, str]]:
    """(start line of the block body, body text) for each ``` fence in a
    Markdown file.

    Only fenced blocks are scanned, because prose about pytest is everywhere in
    doc/ (testing-architecture*.md discusses this very addopts pin at length) and
    none of it is an invocation. Restricting to fences makes those a non-issue
    without a single exclusion pattern.

    Two stated misses: `~~~` fences (none exist in doc/ or AGENTS.md), and
    indented 4-space code blocks.

    An unterminated fence gets a stderr WARNING and no Violation. That split is
    deliberate: "the scanner did not keep up with how people write" and "the repo
    has a violation" are different facts and must not share one exit. Reporting a
    Violation would turn a documentation-style change into a red gate and push
    whoever is editing prose into editing this checker; staying silent would let
    "the scanner quietly stopped scanning" persist forever, since neither the
    whole-tree green nor a fixture would ever show it. This is the first
    non-blocking diagnostic in this file — reuse it rather than inventing another.
    """
    blocks: list[tuple[int, str]] = []
    body: list[str] = []
    open_line = 0
    in_block = False
    for lineno, line in enumerate(text.splitlines(), start=1):
        if MD_FENCE_RE.match(line):
            if in_block:
                blocks.append((open_line + 1, "\n".join(body)))
                body = []
                in_block = False
            else:
                in_block = True
                open_line = lineno
            continue
        if in_block:
            body.append(line)
    if in_block:
        print(
            f"[{PYTEST_INVOCATION_RULE}] warning: unterminated fenced block in "
            f"{path} (opened at line {open_line}) — scan of this file may be incomplete",
            file=sys.stderr,
        )
    return blocks


def _scan_markdown_pytest_invocations() -> list[Violation]:
    """doc/**/*.md plus AGENTS.md — fenced code blocks only."""
    targets: list[Path] = []
    for directory in PYTEST_SCAN_MD_DIRS:
        if directory.is_dir():
            targets.extend(sorted(directory.rglob("*.md")))
    targets.extend(p for p in PYTEST_SCAN_MD_FILES if p.is_file())
    out: list[Violation] = []
    for path in targets:
        text = path.read_text(encoding="utf-8", errors="replace")
        for body_start, body in _fenced_blocks(path, text):
            for offset, logical in _join_line_continuations(body):
                out.extend(_pytest_violations(path, body_start + offset - 1, logical))
    return out


def check_pytest_invocation_marker() -> list[Violation]:
    """Every pytest call site naming a `.py` target must pass its own `-m`."""
    out: list[Violation] = []
    out.extend(_scan_cmake_pytest_invocations())
    out.extend(_scan_shell_pytest_invocations())
    out.extend(_scan_markdown_pytest_invocations())
    return out


# --- no-render-in-benchmark-poll ---------------------------------------------
#
# `RunBenchmarkPass` measures throughput, so anything it does per poll is charged
# to the rate it reports. Materializing a result frame is the expensive thing the
# CLI can do: LUMICE_AcquireResultFrame runs a full DoSnapshot plus the
# RenderConsumer's per-pixel sRGB conversion. Doing it once per poll in the
# drain-count loop dominated wall time, starved drain-window closure, and on CUDA
# let the unbounded session run long enough to trip the 32-bit device PCG
# ray-index cap — a silent fallback to legacy plus a hang. That is not a
# hypothetical: it is what the retired f717a8f5 did, and the fix is the comment
# above LUMICE_GetSimRayCount saying to read the cheap O(1) counter instead.
#
# Why this is a checker rather than a wall-clock test: putting the defect back
# was measured to move CPU wall time by 1.01x and Metal by 0.88x. Every
# timing-based oracle in this repo has zero detection power against it. The
# observable that does separate the two states is "did the pass acquire a frame
# at all", and a source scan answers that at commit time without a run.
#
# The banned names are the C API chokepoint plus this file's own three wrappers
# around it. Since the legacy result getters were removed in favour of the
# LUMICE_ResultFrame handle (see src/include/lumice_base.h), acquiring a frame is the
# only way to reach a render, so the list is closed rather than a sample.
BENCHMARK_PASS_SIGNATURE = re.compile(r"^void RunBenchmarkPass\s*\(", re.MULTILINE)
RENDER_TRIGGERING_CALLS = (
    "LUMICE_AcquireResultFrame",
    "SaveRenderResults",
    "SaveCompositeResults",
    "PrintStats",
)


def check_no_render_in_benchmark_poll() -> list[Violation]:
    """`RunBenchmarkPass` in src/main.cpp must not materialize a result frame.

    Locates the function by a column-0 `void RunBenchmarkPass(` line and ends it
    at the next column-0 `}` — the brace style every top-level function in this
    file uses. Comments are blanked first (code_lines), so the constant docs that
    *name* LUMICE_AcquireResultFrame do not trip the rule.

    Known limitation, stated rather than papered over: if the function is renamed
    or split into helpers, the signature regex matches nothing and this check
    returns empty forever. That is a loss of detection power, not a false
    positive — the same shape as the gaps recorded on the two rules above, and
    the reason test_check_policies_no_render_in_benchmark_poll.py pins the
    boundary-finding behaviour rather than the wording of the pattern.
    """
    out: list[Violation] = []
    path = SRC / "main.cpp"
    if not path.is_file():
        return out
    lines = list(code_lines(path))
    start = None
    for lineno, _orig, code in lines:
        if start is None:
            if BENCHMARK_PASS_SIGNATURE.match(code):
                start = lineno
            continue
        if code.startswith("}"):
            break
        for name in RENDER_TRIGGERING_CALLS:
            if re.search(rf"\b{name}\s*\(", code):
                out.append(
                    Violation(
                        path,
                        lineno,
                        "no-render-in-benchmark-poll",
                        f"`{name}` materializes a result frame (full DoSnapshot + sRGB "
                        "conversion) inside the throughput measurement. Read the live "
                        "counters instead (LUMICE_GetSimRayCount / LUMICE_QueryServerState / "
                        "LUMICE_GetDrainStatus); see the comment above the "
                        "LUMICE_GetSimRayCount call.",
                    )
                )
    return out


# --- no-test-symbol-in-src ----------------------------------------------------
#
# The test-only export surface is spelled LUMICE_TEST_* and lives under test/
# (test/support/lumice_test_api.h). Its whole reason to exist is that the product
# ABI (src/include/lumice_*.h, liblumice) carries no test-only entry point; the
# prefix showing up anywhere under src/ means a hook is migrating into the
# product surface, which is exactly the merge this split was made to prevent.
# A bare prefix match rather than a symbol pattern: a declaration, a call, a
# forward reference and a macro all count, and a test-only name has no
# legitimate spelling under src/ at all.
TEST_SYMBOL_PREFIX = re.compile(r"\bLUMICE_TEST_")


def check_no_test_symbol_in_src() -> list[Violation]:
    """No LUMICE_TEST_ identifier under src/ — the test surface stays in test/.

    Reads code_lines(), so a comment naming the prefix (this file's own rule
    text, or a note in a public header pointing at the test header) is not a hit; a
    string literal containing it would be, which fails toward a false positive
    someone investigates rather than toward green.

    Known limitation, stated rather than papered over: a hook that reaches src/
    under a different prefix is invisible here. The rule pins the one spelling
    the test surface is committed to, not "anything test-shaped".
    """
    out: list[Violation] = []
    for path in cxx_sources(SRC):
        for lineno, _orig, code in code_lines(path):
            if TEST_SYMBOL_PREFIX.search(code):
                out.append(
                    Violation(
                        path,
                        lineno,
                        "no-test-symbol-in-src",
                        "LUMICE_TEST_* is the test-only export surface "
                        "(test/support/lumice_test_api.h, liblumice_testapi) and must not "
                        "appear under src/. A hook a test needs goes in that header; the "
                        "product C API carries no test-only entry point.",
                    )
                )
    return out


# --- restricted CMake set() lists --------------------------------------------
#
# Two files are CMake that a Python checker also has to read: the layer manifest
# (cmake/lumice_layers.cmake) and the export-surface declaration
# (cmake/export_surfaces.cmake). Both are written in one deliberately tiny
# subset, so that this parser and CMake cannot read them differently: `#`
# comments, blank lines, `set(NAME` on its own line, one bare token per line,
# and a lone `)`. Anything else is an error here rather than a line skipped. One
# parser for both, so the subset cannot drift between them; each caller adds its
# own semantics (which names, which tokens) on top.
_RESTRICTED_SET_OPEN = re.compile(r"^set\(([A-Za-z_][A-Za-z0-9_]*)$")
_RESTRICTED_TOKEN = re.compile(r"^[A-Za-z0-9_./-]+$")
# A whole-list reference, `${NAME}` alone on its line: in CMake an unquoted list
# variable expands to its elements. Only callers that pass allow_refs accept it.
_RESTRICTED_REF = re.compile(r"^\$\{([A-Za-z_][A-Za-z0-9_]*)\}$")


class RestrictedCMakeError(Exception):
    def __init__(self, line: int, message: str):
        super().__init__(message)
        self.line = line


def parse_restricted_set_lists(text: str, allow_refs: bool = False) -> list[tuple[int, str, list[tuple[int, str]]]]:
    """Return [(line of `set(`, NAME, [(line, token), ...]), ...] in file order.

    With allow_refs, a `${NAME}` token is returned as is; resolving it is the
    caller's job. Raises RestrictedCMakeError on anything outside the subset.
    """
    lists: list[tuple[int, str, list[tuple[int, str]]]] = []
    current: list[tuple[int, str]] | None = None
    for lineno, raw in enumerate(text.splitlines(), start=1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if current is None:
            m = _RESTRICTED_SET_OPEN.match(line)
            if not m:
                raise RestrictedCMakeError(lineno, f"expected `set(NAME` on its own line here, got `{line}`")
            current = []
            lists.append((lineno, m.group(1), current))
            continue
        if line == ")":
            current = None
            continue
        if not (_RESTRICTED_TOKEN.match(line) or (allow_refs and _RESTRICTED_REF.match(line))):
            raise RestrictedCMakeError(lineno, f"`{line}` is not one bare token (no quotes, variables or commands)")
        current.append((lineno, line))
    if current is not None:
        raise RestrictedCMakeError(len(text.splitlines()), "unterminated set( ... )")
    return lists


# --- export surfaces ----------------------------------------------------------
#
# cmake/export_surfaces.cmake declares, once, which headers each shared library
# exports: the root CMakeLists.txt include()s it and hands each list to
# lumice_apply_export_list(), test/e2e-correctness/test_export_symbol_scope.py
# reads it through parse_export_surfaces() below to know what each built binary
# must export, and analytic-symbol-scope reads it to know which headers form the
# analytic family. Paths are relative to the repository root.
EXPORT_SURFACES_REL = Path("cmake") / "export_surfaces.cmake"
_EXPORT_SURFACE_NAME = re.compile(r"^LUMICE_([A-Z]+)_SURFACE_HEADERS$")


def parse_export_surfaces(text: str) -> dict[str, list[str]]:
    """Return {library key (`ENGINE`, `TESTAPI`, `ANALYTIC`): [repo-relative header, ...]}.

    `${LUMICE_<X>_SURFACE_HEADERS}` expands to a list declared EARLIER in the
    file, as CMake would. Raises RestrictedCMakeError on a name outside
    LUMICE_<X>_SURFACE_HEADERS, a list declared twice, a reference to an
    undeclared (or later) list, or a header named twice in one expanded list.
    """
    out: dict[str, list[str]] = {}
    for open_line, name, tokens in parse_restricted_set_lists(text, allow_refs=True):
        m = _EXPORT_SURFACE_NAME.match(name)
        if not m:
            raise RestrictedCMakeError(open_line, f"`{name}` is not LUMICE_<LIBRARY>_SURFACE_HEADERS")
        key = m.group(1)
        if key in out:
            raise RestrictedCMakeError(open_line, f"`{name}` declared twice")
        headers: list[str] = []
        for lineno, token in tokens:
            ref = _RESTRICTED_REF.match(token)
            if ref:
                rm = _EXPORT_SURFACE_NAME.match(ref.group(1))
                if not rm or rm.group(1) not in out:
                    raise RestrictedCMakeError(lineno, f"`{token}` names no surface list declared above it")
                expanded = out[rm.group(1)]
            else:
                expanded = [token]
            for header in expanded:
                if header in headers:
                    raise RestrictedCMakeError(lineno, f"`{header}` named twice in `{name}`")
                headers.append(header)
        if not headers:
            raise RestrictedCMakeError(open_line, f"`{name}` is empty")
        out[key] = headers
    return out


# --- analytic-symbol-scope ---------------------------------------------------
#
# The public headers under src/include/ form two families. The analytic family
# is the header set liblumice_analytic exports (cmake/export_surfaces.cmake:
# lumice_analytic_core.h, the capability, and lumice_analytic.h over it, which
# adds the library's own management functions); every other header there is an
# engine header (lumice_*.h). The prefix is the boundary between the two families:
# an engine header that declared or named a LUMICE_ANALYTIC_* function would be a
# second definition of what lumice_analytic_core.h already defines, and an
# analytic header naming a LUMICE_* identifier would drag a consumer of the
# published header into the engine's. Code is not a family: the engine libraries
# export the capability (export_surfaces.cmake), so the shells, the bridges and
# the engine may call LUMICE_ANALYTIC_* functions. Paths are derived from
# REPO_ROOT / SRC at call time so a test can point both at a scratch tree.
ANALYTIC_SYMBOL_PREFIX = re.compile(r"\bLUMICE_ANALYTIC_")
# Any LUMICE_ identifier that is not an analytic one — LUMICE_TEST_ included.
NON_ANALYTIC_LUMICE_IDENT = re.compile(r"\bLUMICE_(?!ANALYTIC_)[A-Za-z0-9_]*")
PUBLIC_INCLUDE_REL = Path("include")


def check_analytic_symbol_scope() -> list[Violation]:
    """Engine headers do not spell LUMICE_ANALYTIC_; analytic headers spell no other LUMICE_.

    The analytic family is LUMICE_ANALYTIC_SURFACE_HEADERS of
    cmake/export_surfaces.cmake; a listed header that does not exist is a
    violation, not a skipped file. Reads code_lines(), so comments are not hits
    in either direction — each family's prose may mention the other's names to
    explain the split. Preprocessor lines are code: an `#include "lumice_base.h"` in
    an analytic header is caught through the LUMICE_ identifiers it would have
    to use, not by the include itself, which is the reason for this known
    limitation: an include that the header then never uses is not reported.
    """
    rule = "analytic-symbol-scope"
    decl = REPO_ROOT / EXPORT_SURFACES_REL
    try:
        surfaces = parse_export_surfaces(decl.read_text(encoding="utf-8"))
    except FileNotFoundError:
        return [Violation(decl, 1, rule, "export-surface declaration missing")]
    except RestrictedCMakeError as e:
        return [Violation(decl, e.line, rule, f"unreadable export-surface declaration: {e}")]
    if "ANALYTIC" not in surfaces:
        return [Violation(decl, 1, rule, "declares no LUMICE_ANALYTIC_SURFACE_HEADERS")]
    out: list[Violation] = []
    analytic_headers: set[Path] = set()
    for rel in surfaces["ANALYTIC"]:
        path = REPO_ROOT / rel
        if not path.is_file():
            out.append(Violation(decl, 1, rule, f"LUMICE_ANALYTIC_SURFACE_HEADERS names `{rel}`, which does not exist"))
            continue
        analytic_headers.add(path)
    engine_headers = set((SRC / PUBLIC_INCLUDE_REL).glob("*.h")) - analytic_headers
    for path in sorted(engine_headers | analytic_headers):
        for lineno, _orig, code in code_lines(path):
            if path in engine_headers and ANALYTIC_SYMBOL_PREFIX.search(code):
                out.append(
                    Violation(
                        path,
                        lineno,
                        rule,
                        "LUMICE_ANALYTIC_* is declared by the analytic headers only "
                        "(lumice_analytic_core.h, lumice_analytic.h); an engine header naming it "
                        "would be a second definition of the same function. The engine exports "
                        "the capability through lumice_analytic_core.h (cmake/export_surfaces.cmake).",
                    )
                )
            if path in analytic_headers:
                m = NON_ANALYTIC_LUMICE_IDENT.search(code)
                if m:
                    out.append(
                        Violation(
                            path,
                            lineno,
                            rule,
                            f"`{m.group(0)}` in an analytic header: the published headers share "
                            "no type or name with the engine headers / the test surface "
                            "(doc/interfaces/analytic-api.md section 7). Define an LUMICE_ANALYTIC_* "
                            "counterpart instead.",
                        )
                    )
    return out


# --- layer-inversion ----------------------------------------------------------
#
# The manifest is CMake (include()-able) in the restricted subset read by
# parse_restricted_set_lists() above, without `${...}` references. Anything else
# is an error here rather than a line skipped, because a skipped line is a file
# silently unowned or a layer silently reordered. Paths are derived from REPO_ROOT / SRC
# at call time so a test can point both at a scratch tree.
LAYER_MANIFEST_REL = Path("cmake") / "lumice_layers.cmake"
LAYER_ALLOWLIST_REL = Path("cmake") / "lumice_layer_allowlist.txt"
LAYER_SCAN_SUFFIXES = {".cpp", ".hpp", ".h", ".mm", ".cu", ".cuh", ".metal", ".inl"}
# What lumice_foundation_obj may compile: the CMake side filters its sources by
# suffix, so an .mm or .cu entry would be dropped there without a word.
FOUNDATION_SUFFIXES = {".cpp", ".hpp", ".h"}
LAYER_SHELL_DIRS = ("gui", "launcher")
LAYER_SHELL_FILES = ("main.cpp",)
_MANIFEST_SET_OPEN = re.compile(r"^set\((LUMICE_LAYER_ORDER|LUMICE_LAYER_([a-z][a-z0-9_]*)_FILES)$")
_QUOTED_INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"')


class LayerManifestError(Exception):
    def __init__(self, line: int, message: str):
        super().__init__(message)
        self.line = line


def parse_layer_manifest(text: str) -> tuple[list[str], dict[str, str]]:
    """Return (layer order lowest-first, {src-relative path: layer}).

    Raises LayerManifestError on anything outside the restricted syntax
    (parse_restricted_set_lists, no `${...}` references), on a duplicate path,
    on a FILES list for an undeclared layer (or before the order), and on a
    declared layer without a FILES list.
    """
    try:
        lists = parse_restricted_set_lists(text)
    except RestrictedCMakeError as e:
        raise LayerManifestError(e.line, str(e)) from None
    order: list[str] = []
    owner: dict[str, str] = {}
    seen_lists: set[str] = set()
    for open_line, name, tokens in lists:
        m = _MANIFEST_SET_OPEN.match(f"set({name}")
        if not m:
            raise LayerManifestError(open_line, f"expected `set(LUMICE_LAYER_...` here, got `set({name}`")
        if m.group(1) == "LUMICE_LAYER_ORDER":
            if order or seen_lists:
                raise LayerManifestError(open_line, "LUMICE_LAYER_ORDER must be the first and only order list")
            if not tokens:
                raise LayerManifestError(open_line, "LUMICE_LAYER_ORDER is empty")
            for lineno, token in tokens:
                if token in order:
                    raise LayerManifestError(lineno, f"layer `{token}` declared twice")
                order.append(token)
            continue
        layer = m.group(2)
        if layer not in order:
            raise LayerManifestError(open_line, f"FILES list for `{layer}`, which LUMICE_LAYER_ORDER does not declare")
        if layer in seen_lists:
            raise LayerManifestError(open_line, f"second FILES list for `{layer}`")
        seen_lists.add(layer)
        for lineno, token in tokens:
            if token in owner:
                raise LayerManifestError(lineno, f"`{token}` is owned by both `{owner[token]}` and `{layer}`")
            if layer == "foundation" and Path(token).suffix not in FOUNDATION_SUFFIXES:
                raise LayerManifestError(
                    lineno,
                    f"`{token}`: foundation compiles only {sorted(FOUNDATION_SUFFIXES)} "
                    "(lumice_foundation_obj would drop anything else silently)",
                )
            owner[token] = layer
    missing = [layer for layer in order if layer not in seen_lists]
    if missing:
        raise LayerManifestError(len(text.splitlines()), f"no FILES list for layer(s) {missing}")
    return order, owner


def _is_layer_shell(rel: str) -> bool:
    return rel.split("/")[0] in LAYER_SHELL_DIRS or rel in LAYER_SHELL_FILES


def _resolve_include(rel_from: str, target: str, *, angled: bool = False) -> str | None:
    """The src-relative path an in-tree include names in the compiler's search order.

    Quoted includes search the includer's directory first. Both forms then search
    src/include/ and src/; angle brackets never search the includer's directory.
    Returns None for a header outside src/ (a dependency's, or a generated one).
    """
    candidates = [] if angled else [(SRC / rel_from).parent / target]
    candidates.extend((SRC / "include" / target, SRC / target))
    for c in candidates:
        if c.is_file():
            try:
                return c.resolve().relative_to(SRC.resolve()).as_posix()
            except ValueError:
                return None
    return None


def check_layer_inversion() -> list[Violation]:
    """No #include under src/ points at a higher layer than its includer's.

    Reads code_lines(), so an #include inside a comment is not an edge. Only the
    quote form is read: every in-tree include is written that way, and an
    angle-bracket include of an in-tree header would be a style violation that
    clang-format's include grouping already surfaces. Known limitation: an
    include hidden behind a macro (`#include MACRO`) is not an edge here.
    """
    manifest = REPO_ROOT / LAYER_MANIFEST_REL
    allow_path = REPO_ROOT / LAYER_ALLOWLIST_REL
    rule = "layer-inversion"
    out: list[Violation] = []
    try:
        order, owner = parse_layer_manifest(manifest.read_text(encoding="utf-8"))
    except FileNotFoundError:
        return [Violation(manifest, 1, rule, "layer manifest missing")]
    except LayerManifestError as e:
        return [Violation(manifest, e.line, rule, f"unreadable layer manifest: {e}")]
    shell_rank = len(order)
    rank = {layer: i for i, layer in enumerate(order)}

    allow: dict[str, int] = {}
    if allow_path.is_file():
        for lineno, raw in enumerate(allow_path.read_text(encoding="utf-8").splitlines(), start=1):
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            parts = [p.strip() for p in line.split("->")]
            if len(parts) != 2 or not all(parts):
                out.append(Violation(allow_path, lineno, rule, f"expected `<includer> -> <included>`, got `{line}`"))
                continue
            allow[f"{parts[0]} -> {parts[1]}"] = lineno
    used_allow: set[str] = set()

    manifest_lines = {}
    for lineno, raw in enumerate(manifest.read_text(encoding="utf-8").splitlines(), start=1):
        manifest_lines.setdefault(raw.strip(), lineno)
    for rel in sorted(owner):
        if not (SRC / rel).is_file():
            out.append(
                Violation(manifest, manifest_lines.get(rel, 1), rule, f"`{rel}` is listed but does not exist under src/")
            )

    for path in sorted(SRC.rglob("*")):
        if path.suffix not in LAYER_SCAN_SUFFIXES or not path.is_file():
            continue
        rel = path.relative_to(SRC).as_posix()
        if _is_layer_shell(rel):
            continue
        if rel not in owner:
            out.append(
                Violation(
                    path,
                    1,
                    rule,
                    f"UNOWNED: no layer in {LAYER_MANIFEST_REL.as_posix()} owns this file; add it to the "
                    "layer it belongs to (CMake builds lumice_foundation_obj from the foundation list)",
                )
            )
            continue
        my_rank = rank[owner[rel]]
        for lineno, _orig, code in code_lines(path):
            m = _QUOTED_INCLUDE.match(code)
            if not m:
                continue
            tgt = _resolve_include(rel, m.group(1))
            if tgt is None:
                continue
            if _is_layer_shell(tgt):
                tgt_layer, tgt_rank = "shell", shell_rank
            elif tgt in owner:
                tgt_layer, tgt_rank = owner[tgt], rank[owner[tgt]]
            else:
                continue  # reported as UNOWNED at the target itself
            if tgt_rank <= my_rank:
                continue
            key = f"{rel} -> {tgt}"
            if key in allow:
                used_allow.add(key)
                continue
            out.append(
                Violation(
                    path,
                    lineno,
                    rule,
                    f"{key}: layer `{owner[rel]}` includes the higher layer `{tgt_layer}`. Move the "
                    "shared piece down (or the includer up); the allowlist only shrinks.",
                )
            )
    for key, lineno in sorted(allow.items(), key=lambda kv: kv[1]):
        if key not in used_allow:
            out.append(
                Violation(
                    allow_path,
                    lineno,
                    rule,
                    f"STALE: `{key}` no longer exists as an inverted edge; delete this entry",
                )
            )
    return out


# --- raypath-typed-boundary ---------------------------------------------------
_RAYPATH_INCLUDE = re.compile(r'^\s*#\s*include\s*(?:"([^"]+)"|<([^>]+)>)')
RAYPATH_QUERY_HEADERS = frozenset(
    {
        "raypath/single_path_analysis.hpp",
        "raypath/probe_analysis.hpp",
        "raypath/survey_report.hpp",
        "raypath/path_feature_report.hpp",
        "raypath/workspace.hpp",
        "raypath/query_control.hpp",
    }
)
RAYPATH_VALUE_HEADERS = (
    "raypath/point_result.hpp",
    "raypath/probe_result.hpp",
    "raypath/survey_result.hpp",
    "raypath/feature_report_result.hpp",
    "raypath/survey_context.hpp",
)
RAYPATH_CODEC_SOURCES = (
    "raypath/single_path_json.cpp",
    "raypath/probe_json.cpp",
    "raypath/detail/survey/survey_json.cpp",
    "raypath/detail/path_feature_report_json.cpp",
)


def check_raypath_typed_boundary() -> list[Violation]:
    """Check the promised dependency edges, not semantic purity of the computations.

    Public value and facade closures follow resolved in-tree quoted and angle includes.
    Facades retain their legal declaration dependencies, including config headers that
    themselves import JSON; JSON introduced through a raypath header is forbidden.
    The bridge checks direct edges, while codec sources follow their header closure.
    """
    rule = "raypath-typed-boundary"
    out: list[Violation] = []
    value_roots = list(RAYPATH_VALUE_HEADERS)
    for directory in (SRC / "raypath" / "domain", SRC / "raypath" / "results"):
        value_roots.extend(path.relative_to(SRC).as_posix() for path in sorted(directory.glob("*.hpp")))
    value_roots.extend(path.relative_to(SRC).as_posix() for path in sorted((SRC / "raypath" / "domain").glob("*.cpp")))

    def forbidden_value(target: str) -> bool:
        return (target in RAYPATH_QUERY_HEADERS or target.startswith("raypath/detail/") or
                target.startswith("raypath/") and "json" in Path(target).stem)

    def forbidden_facade(target: str) -> bool:
        return target.startswith("raypath/detail/") or target.startswith("raypath/") and "json" in Path(target).stem

    def walk(root: str, forbidden, reject_json: bool = False, raypath_json_only: bool = False) -> None:
        visited: set[str] = set()
        pending = [(root, root)]
        while pending:
            rel, chain = pending.pop()
            if rel in visited:
                continue
            visited.add(rel)
            path = SRC / rel
            if not path.is_file():
                continue
            for lineno, _orig, code in code_lines(path):
                match = _RAYPATH_INCLUDE.match(code)
                if not match:
                    continue
                included = match.group(1) or match.group(2)
                if (
                    reject_json
                    and (not raypath_json_only or rel.startswith("raypath/"))
                    and included.startswith("nlohmann/")
                ):
                    out.append(Violation(path, lineno, rule, f"{chain} includes JSON"))
                target = _resolve_include(rel, included, angled=match.group(2) is not None)
                if target is None:
                    continue
                if forbidden(target):
                    out.append(Violation(path, lineno, rule, f"{chain} -> {target}: forbidden dependency"))
                elif target.endswith((".hpp", ".h", ".inl")):
                    pending.append((target, f"{chain} -> {target}"))

    for root in value_roots:
        walk(root, forbidden_value, reject_json=True)
    for root in sorted(RAYPATH_QUERY_HEADERS):
        walk(root, forbidden_facade, reject_json=True, raypath_json_only=True)
    for rel in RAYPATH_CODEC_SOURCES:
        walk(rel, lambda target: target in RAYPATH_QUERY_HEADERS)
    bridge = SRC / "server" / "c_api_raypath.cpp"
    if bridge.is_file():
        for lineno, _orig, code in code_lines(bridge):
            match = _RAYPATH_INCLUDE.match(code)
            if match and (target := _resolve_include("server/c_api_raypath.cpp", match.group(1) or match.group(2),
                                                     angled=match.group(2) is not None)):
                if target.startswith("raypath/detail/"):
                    out.append(Violation(bridge, lineno, rule, f"bridge includes {target}"))
    return out


CHECKS = [
    check_getenv_centralization,
    check_env_knob_registration,
    check_gui_api_boundary,
    check_reconciler_widget_include,
    check_no_using_namespace,
    check_struct_layout_parity,
    check_no_config_by_value_copy,
    check_gui_state_field_tier_registration,
    check_no_msvc_unsafe_builtin,
    check_no_default_constructed_crystal_slots,
    check_gui_test_suite_args_sync,
    check_no_bare_print,
    check_msvc_string_literal_limit,
    check_user_defaults_single_write_path,
    check_pytest_invocation_marker,
    check_no_render_in_benchmark_poll,
    check_no_test_symbol_in_src,
    check_analytic_symbol_scope,
    check_layer_inversion,
    check_raypath_typed_boundary,
]


def main() -> int:
    if "--help" in sys.argv or "-h" in sys.argv:
        print(__doc__)
        return 0
    violations: list[Violation] = []
    for check in CHECKS:
        violations.extend(check())
    if violations:
        print("Policy check FAILED:\n", file=sys.stderr)
        for v in sorted(violations, key=lambda x: (str(x.path), x.line)):
            print(v.render(), file=sys.stderr)
        print(
            f"\n{len(violations)} violation(s). See doc/env-var-policy.md and AGENTS.md.",
            file=sys.stderr,
        )
        return 1
    print(
        "Policy check passed (env centralization, knob registration, GUI API boundary, "
        "reconciler-widget-include, using-namespace, struct-layout parity, no-config-by-value-copy, "
        "gui-state-field-tier-registration, no-msvc-unsafe-builtin (builtins and math macros), "
        "no-default-constructed-crystal-slots, gui-test-suite-args-sync, no-bare-print, "
        "msvc-string-literal-limit, user-defaults-single-write-path, "
        "pytest-invocation-marker, no-render-in-benchmark-poll, no-test-symbol-in-src, "
        "analytic-symbol-scope, layer-inversion, raypath-typed-boundary)."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
