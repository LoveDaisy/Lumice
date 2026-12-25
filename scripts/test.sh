#!/usr/bin/env bash
#
# test.sh — one entry point for the local test scopes.
#
#   quick : build + install + gui_unit_test + parallel gui_test correctness pool (+ opt-in Windows)
#   gui   : standalone parallel GUI correctness evidence, no build/install
#   slow  : shared-lib freshness (all required libs) + slow e2e only, no GUI/CTest/fast-e2e
#   full  : build + install + ctest + fast e2e + parallel GUI correctness + serial real-timing GUI
#   pr    : full + shared-lib freshness + slow e2e (accepts --skip-gui)
#   inner : iteration-time fast path — derives the layers from the current diff
#
# Two contracts this script owes its caller, both learned from how the scopes
# used to be assembled by hand:
#
#  1. A layer's command is run in the FOREGROUND, never through a pipe. `cmd |
#     tee log` and `cmd > log 2>&1` hand back the pipeline's last exit status (or
#     hide it in a file), which is how a finished run still needs a second call
#     just to learn pass/fail. Every layer's status is read straight from `$?`
#     and reprinted in one summary table with a single RESULT line, so one
#     invocation is enough to judge the outcome.
#  2. full/pr/inner keep their no-fail-fast sweep. quick executes immediately at
#     any load, retries a red test layer exactly once, then reports FAIL if red
#     again. Only incomplete execution suspends; load never changes the pool.
#     Build/install failure refuses execution of inherited binaries in all scopes.
#     Slow e2e is skipped, with its cause in the summary, when the shared library
#     could not be built.
#
# Product compilation belongs to build.sh; test compilation and execution belong
# here. Cold static trees default to Release; warm trees keep their build type
# and unrelated cache settings. Tests are built incrementally before execution.

set -u
set -o pipefail

ROOT_DIR=$(cd "$(dirname "$0")/.."; pwd)
cd "${ROOT_DIR}" || exit 2

# Exit codes: 0 = requested layers passed, 1 = FAIL,
# 2 = quick SUSPENDED / usage / unmet non-quick precondition.
EXIT_USAGE=2

QUICK_EVIDENCE_ROOT=""
QUICK_RUN=""
QUICK_STOP=0
QUICK_CANCELLED=0
QUICK_TOOL_PID=""
QUICK_SPAWNING=0
QUICK_PENDING_SIGNAL=""

quick_cancel() {
  trap '' INT TERM
  QUICK_CANCELLED=1
  QUICK_STOP=1
  if [[ ${QUICK_SPAWNING} -ne 0 ]]; then
    # Publish $! before cancellation can try to tear down the owned helper.
    QUICK_PENDING_SIGNAL=$1
    return
  fi
  record_layer cancellation SUSPENDED 0 "cancelled during execution; rerun required"
  if [[ -n ${QUICK_TOOL_PID} ]]; then
    kill -TERM "${QUICK_TOOL_PID}" 2>/dev/null || true
    wait "${QUICK_TOOL_PID}" 2>/dev/null || true
  fi
  if [[ -n ${WIN_PID} ]]; then
    kill -TERM "${WIN_PID}" 2>/dev/null || true
    wait "${WIN_PID}" 2>/dev/null || true
  fi
}

quick_finish_spawn() {
  QUICK_SPAWNING=0
  if [[ -n ${QUICK_PENDING_SIGNAL} ]]; then
    local deferred_signal=${QUICK_PENDING_SIGNAL}
    QUICK_PENDING_SIGNAL=""
    quick_cancel "${deferred_signal}"
  fi
}

quick_init() {
  if [[ -z ${QUICK_EVIDENCE_ROOT} ]]; then
    # The git common dir is shared by linked worktrees. Source archives keep a
    # local build ledger instead; never borrow an ancestor checkout's ledger.
    local top common
    top=$(git rev-parse --show-toplevel 2>/dev/null) || top=""
    if [[ ${top} == "${ROOT_DIR}" ]]; then
      common=$(git rev-parse --git-common-dir) || die "cannot locate evidence root"
      QUICK_EVIDENCE_ROOT="$(cd "${common}" && pwd)/quick-gate"
    else
      QUICK_EVIDENCE_ROOT="${ROOT_DIR}/build/quick-gate"
    fi
  fi
  mkdir -p "${QUICK_EVIDENCE_ROOT}/runs" || die "cannot create evidence directory"
  # Retention is best-effort: an old ledger must never prevent a new judgment.
  python3 - "${QUICK_EVIDENCE_ROOT}/runs" <<'QUICK_PRUNE' || true
import shutil
import sys
import time
from pathlib import Path

try:
    cutoff = time.time() - 7 * 24 * 60 * 60
    for path in Path(sys.argv[1]).iterdir():
        try:
            if not path.is_symlink() and path.is_dir() and path.stat().st_mtime < cutoff:
                shutil.rmtree(path)
        except OSError:
            pass
except OSError:
    pass
QUICK_PRUNE
  QUICK_RUN=$(mktemp -d "${QUICK_EVIDENCE_ROOT}/runs/$(date -u +%Y%m%dT%H%M%SZ).XXXXXX") \
    || die "cannot create run directory"
  printf 'quick evidence: %s\n' "${QUICK_RUN}"
  trap 'quick_cancel INT' INT
  trap 'quick_cancel TERM' TERM
}

quick_run_layer() { # name command...; repeat the identical complete layer at most once
  local name=$1 start=${SECONDS} rc=0 attempt
  shift
  [[ ${QUICK_STOP} -eq 0 ]] || return 2
  for attempt in 1 2; do
    rc=0
    quick_tool run "${QUICK_RUN}" "${name}.attempt-${attempt}" "$@" || rc=$?
    if [[ ${QUICK_CANCELLED} -ne 0 || ${rc} -eq 125 || ${rc} -eq 130 || ${rc} -eq 143 ]]; then
      record_layer "${name}" SUSPENDED "$(( SECONDS - start ))" "cancelled or interrupted execution (exit=${rc}); rerun required"
      QUICK_STOP=1
      return 2
    fi
    if [[ ${rc} -eq 0 ]]; then
      record_layer "${name}" PASS "$(( SECONDS - start ))" "attempt=${attempt}; logs=${QUICK_RUN}"
      return 0
    fi
    case "${name}" in
      ctest|fast-e2e|gui-unit|gui-correctness)
        if [[ ${attempt} -eq 1 ]]; then
          printf 'quick: %s red (exit=%s); logs retained; retrying the complete layer once\n' "${name}" "${rc}"
          continue
        fi
        record_layer "${name}" FAIL "$(( SECONDS - start ))" "red exit=${rc}; retry exhausted; logs=${QUICK_RUN}"
        ;;
      *) record_layer "${name}" FAIL "$(( SECONDS - start ))" "exit=${rc}; logs=${QUICK_RUN}" ;;
    esac
    QUICK_STOP=1
    return 1
  done
}

quick_tool() {
  QUICK_SPAWNING=1
  if [[ ${QUICK_CANCELLED} -ne 0 ]]; then
    quick_finish_spawn
    return 125
  fi
  # Explicitly awaited helper, never a detached fire-and-forget process.
  python3 - "$@" <<'QUICK_PYTHON' &
# Embedded in test.sh; quick-only process ownership and evidence retention.
import json
import os
from pathlib import Path
import queue
import signal
import subprocess
import sys
import threading
import time

WINDOWS = sys.platform == "win32"


def save(path, value):
    Path(path).write_text(json.dumps(value, indent=2) + "\n")


class RunCancelled(Exception):
    def __init__(self, signum):
        self.signum = signum


def stop_child(child):
    # Only an explicitly owned group/tree, including on evidence-write failure.
    if WINDOWS:
        try:
            subprocess.run(["taskkill.exe", "/PID", str(child.pid), "/T", "/F"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=5)
        except (OSError, subprocess.TimeoutExpired):
            pass
        if child.poll() is None:
            child.kill()
    else:
        try:
            os.killpg(child.pid, signal.SIGTERM)
        except ProcessLookupError:
            pass
    try:
        child.wait(timeout=2)
    except subprocess.TimeoutExpired:
        if WINDOWS:
            child.kill()
        else:
            try:
                os.killpg(child.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        child.wait(timeout=5)
    if not WINDOWS:
        # The leader can exit on TERM while a descendant ignores it.
        try:
            os.killpg(child.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass


def run(directory, name, argv):
    directory = Path(directory)
    start = time.monotonic()
    child, reader = None, None
    completed = False
    cancelled = None
    previous_handlers = {}
    spawning = False
    pending_cancel = None

    def cancel(signum, _frame):
        nonlocal pending_cancel
        if spawning:
            # Popen must publish the reference before cancellation can unwind.
            pending_cancel = signum
            return
        raise RunCancelled(signum)

    try:
        for signum in (signal.SIGTERM, signal.SIGINT):
            previous_handlers[signum] = signal.signal(signum, cancel)
        with (directory / (name + ".log")).open("wb") as out:
            options = ({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if WINDOWS
                       else {"start_new_session": True})
            spawning = True
            try:
                child = subprocess.Popen(argv, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **options)
            finally:
                spawning = False
            if pending_cancel is not None:
                raise RunCancelled(pending_cancel)
            chunks = queue.Queue()

            def pump():
                try:
                    while True:
                        data = os.read(child.stdout.fileno(), 65536)
                        if not data:
                            break
                        chunks.put(data)
                except OSError as error:
                    chunks.put(error)
                finally:
                    chunks.put(None)

            # Native Windows subprocess pipes are not selectable sockets.
            reader = threading.Thread(target=pump, daemon=True)
            reader.start()
            while True:
                try:
                    data = chunks.get(timeout=1)
                except queue.Empty:
                    continue
                if data is None:
                    break
                if isinstance(data, OSError):
                    raise data
                out.write(data)
                out.flush()
                sys.stdout.buffer.write(data)
                sys.stdout.buffer.flush()
            rc = child.wait()
            if rc < 0:
                rc = 128 - rc
        # Watchdog termination is not a completed correctness verdict. Retain
        # the worker's actual exit separately from the helper's infra sentinel.
        incomplete = "timeout or SIGKILL" if rc in (124, 137) else None
        if name.startswith(("ctest.", "gui-correctness.")):
            with (directory / (name + ".log")).open("rb") as output:
                for line in output:
                    if (name.startswith("ctest.") and b"***Timeout" in line
                            or name.startswith("gui-correctness.") and b"[Watchdog]" in line
                            and (b"aborting." in line or b"Emergency process exit" in line)):
                        incomplete = "test watchdog interrupted execution"
                        break
        save(directory / (name + ".command.json"),
             {"argv": argv, "pid": child.pid, "rc": rc, "seconds": time.monotonic() - start,
              "incomplete": incomplete})
        completed = True
        return 125 if incomplete else rc
    except RunCancelled as error:
        cancelled = error.signum
        return 125
    except OSError as error:
        # A cancellation while reporting an IO error still takes the outer
        # cancellation path; it must not escape as an ordinary test failure.
        print(f"SUSPENDED: {name}: {error}", flush=True)
        try:
            save(directory / (name + ".infra.json"), {"error": str(error)})
        except OSError:
            pass
        return 125
    finally:
        for signum in previous_handlers:
            signal.signal(signum, signal.SIG_IGN)
        try:
            if child is not None:
                if not completed:
                    stop_child(child)
                if reader is not None:
                    reader.join(timeout=2)
                if reader is None or not reader.is_alive():
                    child.stdout.close()
            if cancelled is not None:
                try:
                    save(directory / (name + ".infra.json"),
                         {"signal": cancelled, "pid": child.pid if child else None,
                          "owned_worker_reaped": True})
                except OSError:
                    pass
        finally:
            for signum, handler in previous_handlers.items():
                signal.signal(signum, handler)


def main():
    try:
        if sys.argv[1] == "run":
            return run(sys.argv[2], sys.argv[3], sys.argv[4:])
        raise ValueError("unknown quick helper operation")
    except (RunCancelled, KeyboardInterrupt):
        print("cancelled during execution; rerun required", flush=True)
        return 125
    except (OSError, ValueError) as error:
        print(f"SUSPENDED: quick helper: {error}", flush=True)
        return 125


if __name__ == "__main__":
    sys.exit(main())
QUICK_PYTHON
  QUICK_TOOL_PID=$!
  quick_finish_spawn
  local rc=0
  wait "${QUICK_TOOL_PID}" || rc=$?
  QUICK_TOOL_PID=""
  return "${rc}"
}

usage() {
  echo "Usage:"
  echo "  ./scripts/test.sh <quick|gui|slow|full|pr|inner>"
  echo "  ./scripts/test.sh quick [--evidence-dir <absolute-directory>]"
  echo "  ./scripts/test.sh pr [--skip-gui]"
  echo ""
  echo "SCOPES:"
  echo "  quick:  build + install + gui_unit_test + parallel gui_test correctness pool (--fixed-dt)"
  echo "          + optional native Windows build/ctest leg, in parallel (quick only)"
  echo "  gui:    standalone parallel correctness pool; requires an already built gui_test"
  echo "  slow:   Release shared-build freshness check (liblumice, liblumice_testapi,"
  echo "          non-CUDA liblumice_analytic, and build/Release/shared/bin/Lumice when"
  echo "          LUMICE_BIN is unset) + slow e2e (parallel correctness + serial performance);"
  echo "          no static build, GUI, CTest, or fast e2e — pairs with quick without overlap"
  echo "  full:   build + install + ctest + fast e2e + parallel GUI correctness + serial real-timing GUI"
  echo "  pr:     full + shared-lib freshness check + slow e2e (accepts --skip-gui to skip"
  echo "          both GUI layers and avoid duplicating a prior quick run)"
  echo "  inner:  iteration-time fast path — reads the current diff (merge-base..worktree),"
  echo "          derives the affected test layers, and runs only those plus the five"
  echo "          diff-scoped checkers and format --check. Coarse by design: quick remains"
  echo "          the closing gate. Accepts --files <paths> to derive from an explicit"
  echo "          list instead of the diff."
  echo ""
  echo "ENVIRONMENT:"
  echo "  LUMICE_WIN_QUICK_LEG:        opt in to the Windows closing leg (disabled in CI=1)."
  echo "  LUMICE_WIN_QUICK_HOST / _WS: SSH alias / dedicated workspace (see machines.md)."
  echo "  LUMICE_WIN_QUICK_LOCK_WAIT:  bounded lock queue in seconds (default 600)."
  echo "  LUMICE_WIN_QUICK_TIMEOUT:    remote build/test deadline in seconds (default 3600)."
  echo "  LUMICE_SKIP_GUI_TESTS / CI:  skip the gui_test layers (still build tests)."
  echo "  LUMICE_LIB:                  absolute path to liblumice_testapi; when set, the"
  echo "                               slow and pr scopes trust it and never rebuild."
  echo "  LUMICE_BIN:                  explicit CLI override; when unset, slow checks and"
  echo "                               binds build/Release/shared/bin/Lumice."
  echo ""
  echo "quick/full/pr configure and incrementally build static test targets before running."
  echo "Cold trees default to Release; existing static trees retain their build type."
  echo "inner builds when its derived layers need binaries; docs-only remains build-free."
  echo "slow/pr always check and rebuild the Release shared output tree (build/Release/shared)."
  echo "Never stack quick and pr back-to-back on the same commit; pair quick + slow (or pr --skip-gui)."
  echo "Real-timing on a busy developer machine is best-effort, not a timing calibration."
  echo ""
  echo "QUICK SAFETY NET (full/pr/inner unchanged):"
  echo "  Execute all requested layers immediately, regardless of machine load."
  echo "  Test red: preserve the log, retry the identical complete layer once."
  echo "  Red again: FAIL (exit 1). Cancellation/interruption/infra: SUSPENDED (exit 2)."
  echo "  Build/precondition failure: FAIL (exit 1). Complete requested run: PASS (exit 0)."
  echo "  No load-based pool shrinkage, failure attribution or signature matching."
  echo "  Explicit CI/headless GUI exclusions remain visible, not full GUI closure."
  echo "  Evidence defaults to the shared git common directory's quick-gate directory;"
  echo "  source archives use build/quick-gate. Each invocation has separate logs."
  echo "  Run directories older than seven days are pruned best-effort at startup."
  echo "  No load probes; --window-budget/--quiet-seconds/--probe-interval are removed."
}

die() {
  printf 'test.sh: %s\n' "$1" >&2
  if [[ ( ${SCOPE:-} == quick || ${SCOPE:-} == gui ) && -n ${QUICK_RUN} ]]; then
    record_layer precondition FAIL 0 "$1"
    finish_win_leg
    print_summary "${SCOPE}"
    exit $?
  fi
  exit "${EXIT_USAGE}"
}

# ---------------------------------------------------------------------------
# Layer bookkeeping
# ---------------------------------------------------------------------------

LAYER_NAMES=()
LAYER_STATUS=()
LAYER_SECS=()
LAYER_NOTES=()

record_layer() { # name status seconds note
  LAYER_NAMES+=("$1")
  LAYER_STATUS+=("$2")
  LAYER_SECS+=("$3")
  LAYER_NOTES+=("$4")
}

# Appends to the note of the most recently recorded layer. Used to attach a
# readable hint to a raw tool failure without swallowing the tool's own output.
annotate_last_layer() {
  local last=$(( ${#LAYER_NOTES[@]} - 1 ))
  if [[ ${last} -ge 0 ]]; then
    if [[ -n ${LAYER_NOTES[${last}]} ]]; then
      LAYER_NOTES[${last}]="${LAYER_NOTES[${last}]}; $1"
    else
      LAYER_NOTES[${last}]="$1"
    fi
  fi
}

run_layer() { # name command...
  local name=$1
  shift
  if [[ ( ${SCOPE:-} == quick || ${SCOPE:-} == gui ) ]]; then
    quick_run_layer "${name}" "$@"
    return $?
  fi
  local start=${SECONDS}
  local rc=0
  printf '\n========== [RUN] %s ==========\n' "${name}"
  "$@" || rc=$?
  local elapsed=$(( SECONDS - start ))
  if [[ ${rc} -eq 0 ]]; then
    record_layer "${name}" PASS "${elapsed}" ""
  else
    record_layer "${name}" FAIL "${elapsed}" "exit=${rc}"
  fi
  return ${rc}
}

skip_layer() { # name note
  printf '\n========== [SKIP] %s (%s) ==========\n' "$1" "$2"
  record_layer "$1" SKIP 0 "$2"
}

WIN_SUMMARY=""
WIN_PID=""
WIN_LOG="build/win_quick_leg.last.log"
WIN_START=0

start_win_leg() {
  [[ ${SCOPE} == quick && ${QUICK_STOP} -eq 0 ]] || return 0
  if [[ -z ${LUMICE_WIN_QUICK_LEG:-} || ${CI:-} == 1 ]]; then
    skip_layer win-quick-leg "not-enabled (set LUMICE_WIN_QUICK_LEG=1 outside CI)"
    return 0
  fi
  mkdir -p build
  WIN_LOG="${QUICK_RUN}/win-quick-leg.attempt-1.log"
  WIN_START=${SECONDS}
  printf '\n========== [START] win-quick-leg (parallel; log: %s) ==========\n' "${WIN_LOG}"
  QUICK_SPAWNING=1
  if [[ ${QUICK_CANCELLED} -ne 0 ]]; then
    quick_finish_spawn
    return 2
  fi
  (
    QUICK_TOOL_PID=""
    WIN_PID=""
    QUICK_SPAWNING=0
    QUICK_PENDING_SIGNAL=""
    trap 'quick_cancel INT' INT
    trap 'quick_cancel TERM' TERM
    quick_tool run "${QUICK_RUN}" win-quick-leg.attempt-1 bash scripts/win_quick_leg.sh "${QUICK_CTEST_LABELS}"
  ) > "${QUICK_RUN}/win-helper.log" 2>&1 &
  WIN_PID=$!
  quick_finish_spawn
}

win_leg_passed() { # exit code; the remote protocol owns its own test judgment
  local result count
  result=$(grep '^WIN_LEG_RESULT:' "${WIN_LOG}" | tr -d '\r') || result=""
  count=$(printf '%s\n' "${result}" | grep -c '^WIN_LEG_RESULT:') || true
  WIN_SUMMARY=${result#WIN_LEG_RESULT: }
  [[ $1 -eq 0 && ${count} -eq 1 && ${WIN_SUMMARY} == PASS ]]
}

finish_win_leg() {
  [[ -n ${WIN_PID} ]] || return 0
  local rc=0 attempt
  wait "${WIN_PID}" || rc=$?
  WIN_PID=""
  for attempt in 1 2; do
    if [[ ${QUICK_CANCELLED} -ne 0 || ${rc} -eq 125 || ${rc} -eq 130 || ${rc} -eq 143 ]]; then
      WIN_SUMMARY="reason=cancelled; remote completion unconfirmed"
      break
    fi
    if win_leg_passed "${rc}"; then
      record_layer win-quick-leg PASS "$(( SECONDS - WIN_START ))" "attempt=${attempt}; ${WIN_LOG}"
      return 0
    fi
    if [[ ${QUICK_STOP} -ne 0 || ${attempt} -eq 2 ]]; then break; fi
    printf 'quick: Windows leg red; original logs retained; retrying once\n'
    WIN_LOG="${QUICK_RUN}/win-quick-leg.attempt-2.log"
    rc=0
    quick_tool run "${QUICK_RUN}" win-quick-leg.attempt-2 bash scripts/win_quick_leg.sh "${QUICK_CTEST_LABELS}" || rc=$?
  done
  WIN_SUMMARY="SUSPENDED ${WIN_SUMMARY:-missing-result}; exit=${rc}"
  record_layer win-quick-leg SUSPENDED "$(( SECONDS - WIN_START ))" "${WIN_SUMMARY}; logs=${QUICK_RUN}"
  QUICK_STOP=1
  return 2
}

print_summary_body() { # scope
  local total=${#LAYER_NAMES[@]}
  local width=0 i
  for (( i = 0; i < total; i++ )); do
    if [[ ${#LAYER_NAMES[${i}]} -gt ${width} ]]; then width=${#LAYER_NAMES[${i}]}; fi
  done

  local suspended=0
  local failed=0
  local failed_names=""
  printf '\n========== SUMMARY (scope: %s) ==========\n' "$1"
  for (( i = 0; i < total; i++ )); do
    printf '[%s] %-*s %5ss' "${LAYER_STATUS[${i}]}" "${width}" "${LAYER_NAMES[${i}]}" "${LAYER_SECS[${i}]}"
    if [[ -n ${LAYER_NOTES[${i}]} ]]; then printf '  (%s)' "${LAYER_NOTES[${i}]}"; fi
    printf '\n'
    if [[ ${LAYER_STATUS[${i}]} == SUSPENDED ]]; then suspended=1; fi
    if [[ ${LAYER_STATUS[${i}]} == FAIL ]]; then
      failed=$(( failed + 1 ))
      if [[ -n ${failed_names} ]]; then failed_names="${failed_names}, "; fi
      failed_names="${failed_names}${LAYER_NAMES[${i}]}"
    fi
  done

  local win_suffix=""
  if [[ -n ${WIN_SUMMARY} ]]; then win_suffix=" (win: ${WIN_SUMMARY})"; fi
  if [[ ${suspended} -ne 0 || ( ( $1 == quick || $1 == gui ) && ${QUICK_CANCELLED} -ne 0 ) ]]; then
    printf 'RESULT: SUSPENDED (rerun required; logs=%s)%s\n' "${QUICK_RUN}" "${win_suffix}"
    return 2
  fi
  if [[ ${failed} -eq 0 ]]; then
    printf 'RESULT: PASS%s\n' "${win_suffix}"
    return 0
  fi
  printf 'RESULT: FAIL (%s/%s layers failed: %s)%s\n' "${failed}" "${total}" "${failed_names}" "${win_suffix}"
  return 1
}

print_summary() {
  if [[ $1 != quick && $1 != gui ]]; then print_summary_body "$@"; return $?; fi
  local text rc cancelled
  while :; do
    cancelled=${QUICK_CANCELLED}
    rc=0
    text=$(print_summary_body "$@") || rc=$?
    # Capture runs in a subshell. A parent trap can invalidate its snapshot,
    # including while retaining the text; rebuild before publishing any result.
    [[ ${cancelled} -eq ${QUICK_CANCELLED} ]] || continue
    if ! printf '%s\n' "${text}" > "${QUICK_RUN}/summary.txt"; then
      printf 'RESULT: SUSPENDED (cannot retain summary; rerun required)\n'
      return 2
    fi
    [[ ${cancelled} -eq ${QUICK_CANCELLED} ]] || continue
    # The retained judgment is complete. Commit terminal publication without a
    # late signal splitting its text from its exit status. No work follows it.
    trap '' INT TERM
    [[ ${cancelled} -eq ${QUICK_CANCELLED} ]] || continue
    printf '%s\n' "${text}"
    return "${rc}"
  done
}

# ---------------------------------------------------------------------------
# Preconditions
# ---------------------------------------------------------------------------

STATIC_CACHE="build/cmake_build/static/CMakeCache.txt"
# Native executables selected by these labels must also appear in
# build_static_tests's target list; see test/CMakeLists.txt for registrations.
QUICK_CTEST_LABELS="unit-correctness|composition-correctness|parity|golden-analytic"

detect_build_type() {
  BUILD_TYPE=Release
  if [[ -f ${STATIC_CACHE} ]]; then
    BUILD_TYPE=$(sed -n 's/^CMAKE_BUILD_TYPE:[^=]*=//p' "${STATIC_CACHE}" | head -1)
    [[ -n ${BUILD_TYPE} ]] || die "CMAKE_BUILD_TYPE missing from ${STATIC_CACHE} — set it with cmake -S . -B build/cmake_build/static -DCMAKE_BUILD_TYPE=Release, then rerun test.sh"
  fi
  BUILD_TYPE_LOWER=$(printf '%s' "${BUILD_TYPE}" | tr '[:upper:]' '[:lower:]')
}

# `quick`/`full` lean on bare `pytest` already meaning "fast subset". That is a
# property of pyproject.toml's addopts, so this reads that setting directly
# rather than inferring it from whether some particular slow test shows up in a
# collect — a sentinel test can be renamed or deleted for unrelated reasons, and
# the check would then pass while verifying nothing.
check_pytest_addopts() {
  local block
  block=$(sed -n '/^[[:space:]]*addopts[[:space:]]*=/,/\]/p' pyproject.toml)
  [[ -n ${block} ]] || die "pyproject.toml has no addopts setting — bare pytest would run the FULL suite, not the fast subset"
  printf '%s\n' "${block}" | grep -q -- '-m' \
    || die "pyproject.toml addopts no longer passes -m — bare pytest would run the FULL suite: ${block}"
  printf '%s\n' "${block}" | grep -q 'not slow' \
    || die "pyproject.toml addopts no longer pins 'not slow' — bare pytest would run the FULL suite: ${block}"
}

# Read the positive collection roots from the same configuration pytest uses.
# --ignore does not exclude a root named in testpaths, only discovered children.
# Keep only the dedicated performance root here, not a second list of E2E roots.
PYTEST_PERFORMANCE_ROOT="test/performance"
PYTEST_SLOW_CORRECTNESS_ROOTS=()

preflight_pytest_slow_pools() {
  local roots root performance_count=0
  roots=$(python3 - <<'PYTHON'
import sys

if sys.version_info >= (3, 11):
    import tomllib
else:
    import tomli as tomllib  # pytest's TOML dependency on Python 3.9/3.10

with open("pyproject.toml", "rb") as source:
    roots = tomllib.load(source)["tool"]["pytest"]["ini_options"]["testpaths"]
if not isinstance(roots, list) or not roots or any(
    not isinstance(root, str) or not root or "\n" in root or "\r" in root
    for root in roots
):
    sys.exit("testpaths must be a nonempty array of nonempty, single-line paths")
print("\n".join(roots))
PYTHON
) || die "pytest slow pools: could not read pyproject.toml testpaths — fix that array and ensure python3 has pytest's TOML dependencies"
  PYTEST_SLOW_CORRECTNESS_ROOTS=()
  while IFS= read -r root; do
    if [[ ${root} == "${PYTEST_PERFORMANCE_ROOT}" ]]; then
      performance_count=$(( performance_count + 1 ))
    else
      PYTEST_SLOW_CORRECTNESS_ROOTS+=("${root}")
    fi
  done <<EOF
${roots}
EOF
  [[ ${performance_count} -eq 1 ]] \
    || die "pytest slow pools: testpaths must name ${PYTEST_PERFORMANCE_ROOT} exactly once (got ${performance_count}); roots:
${roots}"
  [[ ${#PYTEST_SLOW_CORRECTNESS_ROOTS[@]} -gt 0 ]] \
    || die "pytest slow pools: testpaths must include at least one correctness root besides ${PYTEST_PERFORMANCE_ROOT}; roots:
${roots}"
}

# ---------------------------------------------------------------------------
# gui_test pools
# ---------------------------------------------------------------------------

# These two invocation literals below own the pool selections. The policy gate
# checks the reference-regeneration and throughput copies against them.
GUI_TEST_BIN=""
SKIP_GUI_FLAG=0

gui_skip_reason() {
  if [[ ${SKIP_GUI_FLAG} -ne 0 ]]; then
    echo "--skip-gui passed"
  elif [[ -n ${LUMICE_SKIP_GUI_TESTS:-} ]]; then
    echo "LUMICE_SKIP_GUI_TESTS set"
  elif [[ -n ${CI:-} ]]; then
    echo "CI environment detected"
  fi
}

run_gui_layer() { # name fixed|real
  local name=$1 pool=$2 reason
  reason=$(gui_skip_reason)
  if [[ -n ${reason} ]]; then
    skip_layer "${name}" "${reason}"
    return 0
  fi
  GUI_TEST_BIN="build/${BUILD_TYPE}/static/bin/gui_test"
  if [[ ! -x ${GUI_TEST_BIN} ]]; then
    record_layer "${name}" FAIL 0 "${GUI_TEST_BIN} not found after test-target build — inspect the build layer"
    printf '\n========== [FAIL] %s: %s not found ==========\n' "${name}" "${GUI_TEST_BIN}"
    return 1
  fi
  local gui_command=()
  if [[ ${pool} == fixed ]]; then
    if [[ ${SCOPE} == quick || ${SCOPE} == gui ]]; then
      gui_command=(python3 scripts/gui_parallel.py --output-root "${QUICK_RUN}")
    elif [[ ${SCOPE} == full || ${SCOPE} == pr ]]; then
      gui_command=(python3 scripts/gui_parallel.py --output-root "${ROOT_DIR}/build/gui-parallel-runs")
    fi
    run_layer "${name}" ${gui_command[@]+"${gui_command[@]}"} "$GUI_TEST_BIN" --fixed-dt --filter "-perf_test,-revert_repushes_server_display_state,-zorder_priority_persists_across_rerun" --no-user-config
  else
    run_layer "${name}" "$GUI_TEST_BIN" --filter "perf_test,revert_repushes_server_display_state,zorder_priority_persists_across_rerun" --no-user-config
  fi
}

# ---------------------------------------------------------------------------
# Layers
# ---------------------------------------------------------------------------

build_static_tests() {
  if [[ ! -f ${STATIC_CACHE} ]] \
      || ! grep -q '^BUILD_TEST:[^=]*=ON' "${STATIC_CACHE}" \
      || ! grep -q '^BUILD_GUI:[^=]*=ON' "${STATIC_CACHE}"; then
    run_layer configure cmake -S . -B build/cmake_build/static -G Ninja \
      -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" -DBUILD_TEST=ON -DBUILD_GUI=ON \
      -DBUILD_SHARED_LIBS=OFF -DCMAKE_INSTALL_PREFIX="${ROOT_DIR}/build/cmake_install/static" \
      || return $?
  fi
  # Keep native targets in sync with the QUICK_CTEST_LABELS registrations in
  # test/CMakeLists.txt and the gui_test target in test/gui/CMakeLists.txt. Add
  # or rename a binary here in the same change as its registration: otherwise
  # this build can pass while CTest later reports a missing executable.
  # Lumice/GUI are the static install dependencies: e2e's loader prefers the
  # install tree, so compiling tests alone would leave a stale CLI there.
  if [[ ${SCOPE} == quick ]]; then
    run_layer build cmake --build build/cmake_build/static --parallel --target Lumice LumiceGUI gui_unit_test gui_test \
      || return $?
  else
    run_layer build cmake --build build/cmake_build/static --parallel --target \
      Lumice LumiceGUI unit_correctness_test capi_header_self_containment_test \
      parity_test golden_analytic_test gui_unit_test composition_correctness_test gui_test \
      || return $?
  fi
  run_layer install cmake --install build/cmake_build/static
}

layer_ctest() {
  # --test-dir instead of cd/pushd: the layer must not leave test.sh in a
  # different working directory than the one the next layer's paths assume.
  run_layer ctest ctest --test-dir build/cmake_build/static \
    -L "${QUICK_CTEST_LABELS}" --output-on-failure
}

layer_fast_e2e() {
  # Layer-level pre-attribution, one line and no test items: a missing binary
  # otherwise surfaces as dozens of individual skip/fail items whose shared
  # root — no binary was found — no per-test message can name. How a binary is
  # discovered stays with the runner's single authority: this layer CALLS
  # find_lumice_binary() and only converts its verdict into a layer FAIL, so
  # future changes to the discovery rules cannot be pre-empted by a stale
  # copy here.
  local probe rc
  probe=$(python3 - <<'PY'
import sys

sys.path.insert(0, ".")
try:
    from test.e2e.runner import find_lumice_binary
except ImportError as e:
    # Synthetic minimal trees (the policy-gate unit-test sandboxes) carry no
    # test/e2e package at all; the preflight is a production-checkout
    # affordance, so a missing authority module degrades to the legacy bare
    # pytest layer instead of refusing. A real checkout always has the module
    # — it is a tracked file — so this branch never fires there.
    print(f"PREFLIGHT_UNAVAILABLE: {e}")
    sys.exit(0)
try:
    print(find_lumice_binary())
except FileNotFoundError as e:
    print(f"BIN_NOT_FOUND: {e}")
    sys.exit(1)
PY
)
  rc=$?
  if [[ ${rc} -ne 0 ]]; then
    printf '\n========== [FAIL] fast-e2e: no Lumice binary found — layer refused before pytest ==========\n'
    printf '%s\n' "${probe}"
    record_layer fast-e2e FAIL 0 "binary discovery failed — full diagnosis in the [FAIL] block above"
    return 1
  fi
  if [[ ${probe} == PREFLIGHT_UNAVAILABLE* ]]; then
    printf '%s\n' "${probe}"
  fi
  # Bare pytest is already the fast subset (pyproject addopts, verified above).
  # -n auto rather than a fixed worker count: the measured xdist ceiling for this
  # suite is ~1.75x and is reached well below full core count, so pinning a
  # number would only hard-code one machine's core count for no gain.
  run_layer fast-e2e pytest -n auto
}

# ---------------------------------------------------------------------------
# inner — the iteration-time fast path
#
# Derivation lives in scripts/test_inner.py (`faces` subcommand): diff ->
# layer map (the configure-time artifact generated from
# cmake/lumice_layers.cmake) -> faces -> the layer plan. This side only
# executes the plan. inner is deliberately coarse — whatever a face misses is
# quick's job to catch, which is why quick stays the closing gate.
# ---------------------------------------------------------------------------

plan_field() { # file key -> value ("" for JSON null)
  python3 -c 'import json,sys
value = json.load(open(sys.argv[1])).get(sys.argv[2])
print("" if value is None else value)' "$1" "$2"
}

plan_layers() { # file -> newline-separated layer list
  python3 -c 'import json,sys
print("\n".join(json.load(open(sys.argv[1]))["layers"]))' "$1"
}

# The one guard every ctest selection inner makes goes through: a -L/-R filter
# that matches zero tests exits 0, so without this an empty selection would read
# as a green layer that ran nothing. (ctest -N prints its "Test #N:" lines
# indented — match the line anywhere, not at column 0.)
ctest_selection_count() { # selector args...
  ctest -N --test-dir build/cmake_build/static "$@" | grep -c 'Test #'
}

guarded_ctest_layer() { # name selector args...
  local name=$1
  shift
  local n
  n=$(ctest_selection_count "$@") || true
  if [[ ${n} -eq 0 ]]; then
    record_layer "${name}" FAIL 0 "ctest selection matched 0 tests ($*) — refused to run an empty selection"
    printf '\n========== [FAIL] %s: ctest selection matched 0 tests ==========\n' "${name}"
    return 0
  fi
  run_layer "${name}" ctest --test-dir build/cmake_build/static --output-on-failure "$@"
}

run_inner() {
  # The plan travels through a temp file OUTSIDE the repo: inner writes no
  # repository state (the idempotency contract), so reruns never perturb the
  # diff they derive from.
  local plan
  plan=$(mktemp) || die "inner: mktemp failed"
  local plan_argv=(faces)
  if [[ ${#INNER_FILES[@]} -gt 0 ]]; then
    plan_argv+=(--files "${INNER_FILES[@]}")
  fi

  printf 'test.sh: scope=inner  deriving faces (chain below)\n'
  python3 scripts/test_inner.py "${plan_argv[@]}" > "${plan}"
  local rc=$?
  if [[ ${rc} -ne 0 ]]; then
    rm -f "${plan}"
    # 2 = the derivation refused (unknown face, stale layer map): nothing ran.
    exit "${rc}"
  fi

  local INNER_LAYERS=()
  local l
  while IFS= read -r l; do
    [[ -n ${l} ]] && INNER_LAYERS+=("${l}")
  done < <(plan_layers "${plan}")

  has_inner_layer() {
    local x
    for x in ${INNER_LAYERS[@]+"${INNER_LAYERS[@]}"}; do
      [[ ${x} == "$1" ]] && return 0
    done
    return 1
  }

  if [[ $(plan_field "${plan}" build_needed) == True ]]; then
    detect_build_type
    # Never re-enter the product builder: it deliberately disables test targets.
    # A failed build refuses execution rather than running inherited binaries.
    if ! build_static_tests; then
      rm -f "${plan}"
      print_summary inner
      return 1
    fi
  fi

  # The build may have regenerated CTest registrations; refuse a coverage
  # shortcut unless its actual command/properties still match the parent run.
  if [[ $(plan_field "${plan}" build_needed) == True ]]; then
    if ! python3 scripts/test_inner.py coverage --plan-file "${plan}"; then
      record_layer coverage FAIL 0 "CTest containment could not be verified"
      rm -f "${plan}"
      print_summary inner
      return 1
    fi
  fi

  if has_inner_layer ctest; then
    guarded_ctest_layer ctest -L "${QUICK_CTEST_LABELS}"
  fi
  if has_inner_layer ctest-unit-correctness; then
    guarded_ctest_layer ctest-unit-correctness -L unit-correctness
  fi
  # The selected gTest layers reconcile parsed suites against the native list;
  # the shared runner then accounts for nonempty execution and complete XML.
  if has_inner_layer unit-gtest; then
    run_layer unit-gtest python3 scripts/test_inner.py gtest --plan-file "${plan}" --target unit
  fi
  if has_inner_layer parity; then
    guarded_ctest_layer parity -R LumiceParityTest
  fi
  if has_inner_layer composition-gui; then
    guarded_ctest_layer composition-gui -R LumiceCompositionCorrectnessTest
  fi
  if has_inner_layer golden-analytic; then
    guarded_ctest_layer golden-analytic -R LumiceGoldenAnalyticTest
  fi
  if has_inner_layer gui-correctness; then
    run_gui_layer gui-correctness fixed
  fi
  if has_inner_layer fast-e2e; then
    check_pytest_addopts
    layer_fast_e2e
  fi
  if has_inner_layer script-unit-pytest; then
    run_layer script-unit-pytest pytest -q test/unit-correctness/scripts
  fi
  # Always-on layers, last so their short output stays adjacent to the summary.
  if has_inner_layer checkers; then
    run_layer checkers python3 scripts/test_inner.py checkers --base "$(plan_field "${plan}" base)"
  fi
  if has_inner_layer format; then
    run_layer format ./scripts/format.sh --check
  fi

  rm -f "${plan}"
  print_summary inner
}

# Two phases, mirroring CI's e2e-slow job: the throughput gates must not measure
# under the concurrent load of the parallel phase, so they run alone afterwards.
# Phase 2 runs even if phase 1 failed (same no-fail-fast reasoning as the layers).
layer_slow_e2e_cmd() {
  local rc1=0 rc2=0 start=${SECONDS}
  printf '\n---------- slow-e2e/correctness (parallel) ----------\n'
  pytest "${PYTEST_SLOW_CORRECTNESS_ROOTS[@]}" -n 3 -m slow || rc1=$?
  printf 'slow-e2e/correctness: exit=%s elapsed=%ss\n' "${rc1}" "$(( SECONDS - start ))"
  start=${SECONDS}
  printf '\n---------- slow-e2e/performance (serial) ----------\n'
  pytest "${PYTEST_PERFORMANCE_ROOT}" -m slow || rc2=$?
  printf 'slow-e2e/performance: exit=%s elapsed=%ss\n' "${rc2}" "$(( SECONDS - start ))"
  [[ ${rc1} -eq 0 ]] || return ${rc1}
  return ${rc2}
}

# ---------------------------------------------------------------------------
# Shared library (slow and pr scopes)
# ---------------------------------------------------------------------------

# Shared-library consumers in slow-e2e always target the Release output tree:
#   - test/e2e/capi_runner.py::_find_lib() calls lib_candidates() with its
#     Release default (anchored on build/Release/shared/lib).
#   - test/e2e-correctness/test_export_symbol_scope.py inspects
#     build/Release/shared directly (fails on missing libs when the directory
#     exists, skips when absent).
#   - Shared CLI output lives at build/Release/shared/bin/Lumice (rpath ->
#     build/Release/shared/lib), matching CI's e2e-slow job.
# Pin slow/pr's shared build and checks to Release independently of the static
# tree's CMAKE_BUILD_TYPE, and never let install-tree copies mask missing
# build/Release/shared artifacts.
SHARED_BUILD_TYPE="Release"
SHARED_BUILD_TYPE_LOWER="release"
SHARED_OUT_DIR="build/${SHARED_BUILD_TYPE}/shared"
SHARED_CLI_BIN="${SHARED_OUT_DIR}/bin/Lumice"
SHARED_LIB_CANDIDATES=""
REQUIRED_SHARED_LIBS=()

# Read — not copied — out of test/e2e/capi_runner.py, because that is the code
# which actually loads the library: a copy is a second source of truth that goes
# stale silently. Always query its Release candidate list so static Debug trees
# never divert shared-library checks to build/Debug/shared.
read_shared_lib_candidates() {
  local out bad
  out=$(python3 -c '
import sys
from pathlib import Path
sys.path.insert(0, ".")
from test.e2e.capi_runner import lib_candidates
for p in lib_candidates(Path("."), sys.argv[1]):
    print(p)
' "${SHARED_BUILD_TYPE}") || die "shared-lib candidates: could not read test/e2e/capi_runner.py::lib_candidates via python3 — the ${SCOPE} scope cannot tell which library the slow e2e layer would load"
  [[ -n ${out} ]] || die "shared-lib candidates: capi_runner.py::lib_candidates returned nothing"
  # Shape check, in the same fail-loud spirit as the policy gate's filter
  # extraction: it cannot prove the list is right (nothing here can — that is the
  # point of reading it from the loader), but it does catch a refactor that
  # leaves the function importable while returning something that is no longer
  # a list of library paths.
  bad=$(printf '%s\n' "${out}" | grep -vE 'liblumice_testapi\.(dylib|so)$')
  [[ -z ${bad} ]] || die "shared-lib candidates: capi_runner.py::lib_candidates returned a non-library path:
${bad}"
  printf '%s' "${out}"
}

# Reads what preflight resolved rather than resolving on demand, so the python3
# call happens once per run and before any layer. Unset means a caller reached
# here without the preflight the slow/pr scopes do — an empty candidate list would
# otherwise read as "library not found", which is a wrong answer that looks like
# a normal one.
shared_lib_candidates() {
  [[ -n ${SHARED_LIB_CANDIDATES} ]] \
    || die "shared_lib_candidates called before read_shared_lib_candidates — no candidate list to search"
  printf '%s\n' "${SHARED_LIB_CANDIDATES}"
}

# Only accept candidates inside the Release output tree (build/Release/shared/).
# capi_runner.py::lib_candidates() also lists install/build fallbacks, which must
# not mask missing build/Release/shared libraries needed by export-surface tests.
find_shared_lib() {
  local c
  while IFS= read -r c; do
    case "${c}" in
      "${SHARED_OUT_DIR}"/*|"./${SHARED_OUT_DIR}"/*)
        if [[ -f ${c} ]]; then
          printf '%s' "${c}"
          return 0
        fi
        ;;
    esac
  done <<EOF
$(shared_lib_candidates)
EOF
  return 1
}

# Match scripts/check_export_surface.py::cuda_configured: a CUDA shared
# configure does not build liblumice_analytic (doc/interfaces/analytic-api.md §2.3).
shared_cuda_configured() {
  local cache
  for cache in "build/CMakeCache.txt" "build/cmake_build/shared/CMakeCache.txt"; do
    if [[ -f ${cache} ]] \
        && grep -qiE '^BUILD_SHARED_LIBS:[^=]+=(ON|YES|TRUE|1)[[:space:]]*$' "${cache}" \
        && grep -qiE '^LUMICE_CUDA_ENABLED:[^=]+=(ON|YES|TRUE|1)[[:space:]]*$' "${cache}"; then
      return 0
    fi
  done
  return 1
}

# Given the resolved liblumice_testapi.<ext> path, populate REQUIRED_SHARED_LIBS
# with every shared library slow-e2e expects in that directory: liblumice_testapi,
# liblumice, and (for non-CUDA builds) liblumice_analytic. A partial target build
# can leave liblumice_testapi present and fresh while its sibling libraries are
# absent or stale.
resolve_required_shared_libs() { # testapi_lib
  local testapi=$1 dir ext
  dir=$(dirname "${testapi}")
  ext=${testapi##*.}
  REQUIRED_SHARED_LIBS=("${testapi}" "${dir}/liblumice.${ext}")
  if ! shared_cuda_configured; then
    REQUIRED_SHARED_LIBS+=("${dir}/liblumice_analytic.${ext}")
  fi
}

# The slow scope has no static build, so when LUMICE_BIN is unset it relies on
# the Release shared CLI (build/Release/shared/bin/Lumice) and includes it in
# completeness and freshness checks.
need_shared_cli() {
  [[ ${SCOPE} == slow && -z ${LUMICE_BIN:-} ]]
}

# Resolve only the Release shared build-tree CLI (build/Release/shared/bin/Lumice).
# Never prefer build/cmake_install/shared/Lumice: an older install copy (whose
# rpath loads build/cmake_install/shared/lib) could silently mask a missing or
# newer build-tree CLI. Callers wanting another binary can pass LUMICE_BIN.
find_shared_cli() {
  if [[ -f ${SHARED_CLI_BIN} && -x ${SHARED_CLI_BIN} ]]; then
    printf '%s/%s' "${ROOT_DIR}" "${SHARED_CLI_BIN}"
    return 0
  fi
  return 1
}

missing_shared_artifacts() { # prints comma-separated missing paths, or empty
  local p missing=""
  for p in ${REQUIRED_SHARED_LIBS[@]+"${REQUIRED_SHARED_LIBS[@]}"}; do
    if [[ ! -f ${p} ]]; then
      if [[ -n ${missing} ]]; then missing="${missing}, "; fi
      missing="${missing}${p}"
    fi
  done
  if need_shared_cli && [[ ! -f ${SHARED_CLI_BIN} || ! -x ${SHARED_CLI_BIN} ]]; then
    if [[ -n ${missing} ]]; then missing="${missing}, "; fi
    missing="${missing}${SHARED_CLI_BIN}"
  fi
  printf '%s' "${missing}"
}

# Written after a successful shared build. The library's own mtime is not a
# sufficient reference point: a source change that the shared flavor does not
# compile (src/gui/, which this flavor does not build) leaves ninja with nothing
# to relink, so the .dylib stays older than that source forever and every
# subsequent run would re-report "stale" and rebuild again. The question the
# check actually wants to ask is "have sources changed since a build last
# succeeded", which is what the stamp records. Living under the shared build
# tree, it is removed by `build.sh -ks` along with everything else it vouches for.
SHARED_STAMP="build/cmake_build/shared/.lumice_test_sh_build_stamp"

# mtime, not git state: a locally modified but uncommitted source file is exactly
# the case where a stale library produces failures that look like real
# regressions. Consequence worth knowing: right after a fresh clone or a branch
# switch, every source file is newer than any pre-existing library, so this
# reports stale and rebuilds. That is the safe direction, not a defect.
# Evaluates against the oldest required artifact so a partial rebuild of only
# liblumice_testapi cannot hide a stale sibling or shared CLI.
shared_lib_stale_reason() { # artifacts...
  local ref="" p newer
  for p in "$@"; do
    if [[ -z ${ref} || ${p} -ot ${ref} ]]; then ref=${p}; fi
  done
  # The stamp only ever moves the reference point forward, never back.
  if [[ -f ${SHARED_STAMP} && ${SHARED_STAMP} -nt ${ref} ]]; then ref=${SHARED_STAMP}; fi
  # The test-only bridge and export declaration also feed these shared libraries.
  # Other test sources do not: scanning all of test/ would rebuild for unrelated tests.
  newer=$(find src CMakeLists.txt cmake/CPM.cmake cmake/export_surfaces.cmake \
    test/support/lumice_test_api.h test/support/lumice_test_api.cpp \
    -newer "${ref}" -print 2>/dev/null | head -1)
  if [[ -n ${newer} ]]; then printf 'stale (%s is newer)' "${newer}"; fi
}

ensure_shared_lib() {
  local lib reason missing
  local check_artifacts=()
  if [[ -n ${LUMICE_LIB:-} ]]; then
    if [[ ! -f ${LUMICE_LIB} ]]; then
      record_layer shared-lib FAIL 0 "LUMICE_LIB=${LUMICE_LIB} does not exist"
      return 1
    fi
    if need_shared_cli && ! find_shared_cli >/dev/null; then
      record_layer shared-lib FAIL 0 "LUMICE_LIB=${LUMICE_LIB} set (not rebuilt), but ${SHARED_CLI_BIN} is missing and LUMICE_BIN is unset"
      return 1
    fi
    skip_layer shared-lib "LUMICE_LIB=${LUMICE_LIB} — caller-supplied, not rebuilt"
    return 0
  fi

  lib=$(find_shared_lib) || lib=""
  if [[ -z ${lib} ]]; then
    reason="missing (${SHARED_OUT_DIR}/lib/liblumice_testapi)"
  else
    resolve_required_shared_libs "${lib}"
    missing=$(missing_shared_artifacts)
    if [[ -n ${missing} ]]; then
      reason="missing (${missing})"
    else
      check_artifacts=("${REQUIRED_SHARED_LIBS[@]}")
      if need_shared_cli; then
        check_artifacts+=("${SHARED_CLI_BIN}")
      fi
      reason=$(shared_lib_stale_reason "${check_artifacts[@]}")
      if [[ -z ${reason} ]]; then
        if need_shared_cli; then
          skip_layer shared-lib "${lib} (+ required siblings & ${SHARED_CLI_BIN}) present and fresh"
        else
          skip_layer shared-lib "${lib} (+ required siblings) present and fresh"
        fi
        return 0
      fi
    fi
  fi

  printf '\ntest.sh: shared build (%s) %s — rebuilding with ./scripts/build.sh -sj %s\n' \
    "${SHARED_OUT_DIR}" "${reason}" "${SHARED_BUILD_TYPE_LOWER}"
  run_layer shared-lib ./scripts/build.sh -sj "${SHARED_BUILD_TYPE_LOWER}"
  local rc=$?
  annotate_last_layer "${reason}"
  if [[ ${rc} -eq 0 ]]; then
    # Only after the build succeeded, and only if every required Release output
    # artifact was produced: a partial build must not be recorded as fresh.
    lib=$(find_shared_lib) || lib=""
    if [[ -z ${lib} ]]; then
      annotate_last_layer "build succeeded but no liblumice_testapi found under ${SHARED_OUT_DIR}"
      rc=1
      LAYER_STATUS[$(( ${#LAYER_STATUS[@]} - 1 ))]=FAIL
    else
      resolve_required_shared_libs "${lib}"
      missing=$(missing_shared_artifacts)
      if [[ -n ${missing} ]]; then
        annotate_last_layer "build succeeded but required shared artifact missing: ${missing}"
        rc=1
        LAYER_STATUS[$(( ${#LAYER_STATUS[@]} - 1 ))]=FAIL
      else
        : > "${SHARED_STAMP}" || printf 'test.sh: warning: could not write %s\n' "${SHARED_STAMP}" >&2
      fi
    fi
  fi
  return ${rc}
}

# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

if [[ $# -eq 0 ]]; then
  usage >&2
  exit "${EXIT_USAGE}"
fi

SCOPE=$1
INNER_FILES=()
case "${SCOPE}" in
  quick|gui|slow|full|pr) ;;
  inner)
    shift
    if [[ $# -gt 0 ]]; then
      [[ $1 == --files ]] || die "inner: unexpected argument: $1 (only --files <paths> is accepted)"
      shift
      [[ $# -gt 0 ]] || die "inner: --files needs at least one path"
      INNER_FILES=("$@")
    fi
    ;;
  -h|--help|help)
    usage
    exit 0
    ;;
  *)
    printf 'test.sh: unknown scope %s\n\n' "${SCOPE}" >&2
    usage >&2
    exit "${EXIT_USAGE}"
    ;;
esac

if [[ ${SCOPE} == inner ]]; then
  run_inner
  exit $?
fi

if [[ ${SCOPE} == quick || ${SCOPE} == gui ]]; then
  shift
  while [[ $# -gt 0 ]]; do
    [[ $# -ge 2 ]] || die "quick: option needs a value: $1"
    case "$1" in
      --evidence-dir)
        [[ $2 == /* ]] || die "quick: --evidence-dir must be absolute"
        QUICK_EVIDENCE_ROOT=$2 ;;
      --window-budget|--quiet-seconds|--probe-interval)
        die "quick: $1 was removed; correctness layers execute without load windows" ;;
      *) die "quick: unknown option: $1" ;;
    esac
    shift 2
  done
  quick_init
elif [[ ${SCOPE} == pr ]]; then
  shift
  while [[ $# -gt 0 ]]; do
    case "$1" in
      --skip-gui) SKIP_GUI_FLAG=1 ;;
      *) die "pr: unknown option: $1 (only --skip-gui is accepted)" ;;
    esac
    shift
  done
fi

if [[ $# -gt 1 ]]; then
  shift
  printf 'test.sh: unexpected extra arguments: %s\n\n' "$*" >&2
  usage >&2
  exit "${EXIT_USAGE}"
fi

if [[ ${SCOPE} != slow ]]; then
  detect_build_type
fi
if [[ ${SCOPE} == gui ]]; then
  run_gui_layer gui-correctness fixed
  print_summary gui
  exit $?
fi
if [[ ${SCOPE} == full || ${SCOPE} == pr ]]; then check_pytest_addopts; fi
# Resolve before any layer runs, so a read failure costs nothing already spent.
if [[ ${SCOPE} == pr || ${SCOPE} == slow ]]; then
  preflight_pytest_slow_pools
  SHARED_LIB_CANDIDATES=$(read_shared_lib_candidates) || exit $?
fi

if [[ ${SCOPE} == slow ]]; then
  printf 'test.sh: scope=%s  build_type=%s  flavor=shared\n' "${SCOPE}" "${SHARED_BUILD_TYPE}"
  if ensure_shared_lib; then
    SHARED_CLI=""
    if [[ -z ${LUMICE_BIN:-} ]]; then
      SHARED_CLI=$(find_shared_cli) || SHARED_CLI=""
      if [[ -z ${SHARED_CLI} ]]; then
        record_layer slow-e2e FAIL 0 "${SHARED_CLI_BIN} not found and LUMICE_BIN is unset — refused before pytest"
        printf '\n========== [FAIL] slow-e2e: %s not found ==========\n' "${SHARED_CLI_BIN}"
        print_summary slow
        exit $?
      fi
      export LUMICE_BIN="${SHARED_CLI}"
    fi
    run_layer slow-e2e layer_slow_e2e_cmd
  else
    skip_layer slow-e2e "skipped because the shared build could not be provided"
  fi
  print_summary slow
  exit $?
fi

printf 'test.sh: scope=%s  build_type=%s  flavor=static\n' "${SCOPE}" "${BUILD_TYPE}"

start_win_leg
if ! build_static_tests; then
  finish_win_leg
  print_summary "${SCOPE}"
  exit $?
fi
if [[ ${SCOPE} == quick ]]; then
  if [[ ${QUICK_STOP} -eq 0 ]]; then
    run_layer gui-unit "build/${BUILD_TYPE}/static/bin/gui_unit_test" || QUICK_STOP=1
  fi
  if [[ ${QUICK_STOP} -eq 0 ]]; then run_gui_layer gui-correctness fixed || QUICK_STOP=1; fi
else
  layer_ctest
  layer_fast_e2e
  run_gui_layer gui-correctness fixed
fi

if [[ ${SCOPE} == full || ${SCOPE} == pr ]]; then
  run_gui_layer gui-real-timing real
fi

if [[ ${SCOPE} == pr ]]; then
  if ensure_shared_lib; then
    run_layer slow-e2e layer_slow_e2e_cmd
  else
    skip_layer slow-e2e "skipped because the shared library could not be provided"
  fi
fi

finish_win_leg
print_summary "${SCOPE}"
exit $?


