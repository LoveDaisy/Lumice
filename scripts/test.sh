#!/usr/bin/env bash
#
# test.sh — one entry point for the local test scopes.
#
#   quick : ctest + fast e2e + gui_test correctness pool + optional Windows leg
#           (the closing gate; Windows runs concurrently, not in full/pr/inner)
#   full  : quick + gui_test real-timing pool
#   pr    : full + shared-lib freshness + slow e2e (the CI e2e-slow shape)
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
#  2. full/pr/inner keep their no-fail-fast sweep. quick waits for a low-load
#     window before tests and once more before retrying a red layer exactly once.
#     No window or a second red suspends the run, never shrinks a passing pool.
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
QUICK_WINDOW_BUDGET=600
QUICK_QUIET_SECONDS=120
QUICK_PROBE_INTERVAL=5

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

quick_wait_window() {
  quick_tool window "${QUICK_RUN}" "$1" "${QUICK_WINDOW_BUDGET}" \
    "${QUICK_QUIET_SECONDS}" "${QUICK_PROBE_INTERVAL}"
}

quick_run_layer() { # name command...; repeat the identical complete layer at most once
  local name=$1 start=${SECONDS} rc=0 attempt
  shift
  [[ ${QUICK_STOP} -eq 0 ]] || return 2
  case "${name}" in
    ctest|fast-e2e|gui-correctness)
      if ! quick_wait_window "${name}.before"; then
        local note="no sustained-low-load window; rerun required"
        if [[ ${QUICK_CANCELLED} -ne 0 ]]; then note="cancelled during execution; rerun required"; fi
        record_layer "${name}" SUSPENDED "$(( SECONDS - start ))" "${note}"
        QUICK_STOP=1
        return 2
      fi
      ;;
  esac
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
      ctest|fast-e2e|gui-correctness)
        if [[ ${attempt} -eq 1 ]]; then
          printf 'quick: %s red (exit=%s); logs retained; waiting before the single retry\n' "${name}" "${rc}"
          if quick_wait_window "${name}.retry"; then continue; fi
        fi
        record_layer "${name}" SUSPENDED "$(( SECONDS - start ))" "red exit=${rc}; retry exhausted or no retry window; logs=${QUICK_RUN}"
        ;;
      *) record_layer "${name}" FAIL "$(( SECONDS - start ))" "exit=${rc}; logs=${QUICK_RUN}" ;;
    esac
    QUICK_STOP=1
    return 2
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
# Embedded in test.sh; quick-only process ownership and load-window safety net.
import json
import math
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


def command(*args, encoding=None):
    return subprocess.check_output(args, text=True, encoding=encoding,
                                   stderr=subprocess.STDOUT, timeout=10).strip()


def process_snapshot():
    if WINDOWS:
        # Windows has no loadavg. The formatted counter uses one logical CPU's
        # percent, like POSIX ps; PID 0 is the idle counter, not external work.
        script = r'''[Console]::OutputEncoding=New-Object System.Text.UTF8Encoding; $cpu=@{}; Get-CimInstance Win32_PerfFormattedData_PerfProc_Process | ForEach-Object {
$cpu[[int]$_.IDProcess]=[double]$_.PercentProcessorTime }; @(Get-CimInstance Win32_Process | ForEach-Object {
[pscustomobject]@{pid=[int]$_.ProcessId; ppid=[int]$_.ParentProcessId;
cpu=$cpu[[int]$_.ProcessId]; name=$_.Name} }) | ConvertTo-Json -Compress'''
        raw = command("powershell.exe", "-NoProfile", "-NonInteractive", "-Command", script,
                      encoding="utf-8")
        data = json.loads(raw)
        if not isinstance(data, list) or not data:
            raise ValueError("empty Windows process snapshot")
        rows = [(int(p["pid"]), int(p["ppid"]), float(p["cpu"] or 0), p["name"])
                for p in data if int(p["pid"]) != 0]
        return raw, rows, None
    raw = command("ps", "-axo", "pid=,ppid=,pcpu=,comm=")
    rows = []
    for line in raw.splitlines():
        pid, ppid, cpu, name = line.strip().split(None, 3)
        rows.append((int(pid), int(ppid), float(cpu), name))
    return raw, rows, os.getloadavg()[1]


def probe():
    raw, rows, load5 = process_snapshot()
    if not rows or any(not math.isfinite(cpu) or cpu < 0 for _, _, cpu, _ in rows):
        raise ValueError("invalid process CPU snapshot")
    if load5 is not None and (not math.isfinite(load5) or load5 < 0):
        raise ValueError("invalid five-minute load")
    ours = {os.getpid(), os.getppid()}
    while True:
        more = {pid for pid, ppid, _, _ in rows if ppid in ours}
        if more <= ours:
            break
        ours |= more
    external = [(pid, cpu, name) for pid, _, cpu, name in rows if pid not in ours]
    cores = os.cpu_count() or 1
    # Aggregate ALL external work. The >=80% list is diagnostic only: twelve
    # processes at 75% still occupy nine cores, not zero cores.
    external_cpu = sum(cpu for _, cpu, _ in external)
    gui = [pid for pid, _, name in external
           if Path(name.replace("\\", "/")).name.lower() in {"gui_test", "gui_test.exe"}]
    return {"time": time.time(), "load5": load5, "cores": cores,
            "external_cpu": external_cpu, "other_gui": gui,
            "high_cpu": [{"pid": pid, "cpu": cpu, "command": name}
                         for pid, cpu, name in external if cpu >= 80],
            "process_snapshot": raw,
            "busy": bool(gui or external_cpu >= 50 * cores
                         or (load5 is not None and load5 >= cores))}


def window(directory, name, budget, quiet, interval):
    start = time.monotonic()
    deadline = start + budget
    low_since = None
    path = Path(directory) / (name + ".window.jsonl")
    with path.open("a") as out:
        while True:
            try:
                sample = probe()
            except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as error:
                sample = {"time": time.time(), "busy": None, "error": str(error)}
            now = time.monotonic()
            quiet_reset = low_since is not None and sample["busy"] is not False
            if sample["busy"] is False:
                if low_since is None:
                    low_since = now
            else:
                low_since = None
            ready = low_since is not None and now - low_since >= quiet
            sample.update(elapsed=now - start, sustained_low=0 if low_since is None else now - low_since,
                          decision="ready" if ready and now <= deadline else
                          "exhausted" if now >= deadline else "wait")
            if quiet_reset:
                sample["quiet_reset"] = True
            # Scalar observations suffice between decisions; retain raw process
            # evidence only at readiness, exhaustion or a quiet-interval reset.
            if sample["decision"] == "wait" and not quiet_reset:
                sample.pop("process_snapshot", None)
            out.write(json.dumps(sample) + "\n")
            out.flush()
            print(f"WINDOW {name}: {sample['decision']} busy={sample['busy']} "
                  f"low={sample['sustained_low']:.1f}s elapsed={sample['elapsed']:.1f}s", flush=True)
            if sample["decision"] == "ready":
                return 0
            if sample["decision"] == "exhausted":
                return 125
            time.sleep(min(interval, max(0, deadline - time.monotonic())))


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
        save(directory / (name + ".command.json"),
             {"argv": argv, "pid": child.pid, "rc": rc, "seconds": time.monotonic() - start})
        completed = True
        return rc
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
        if sys.argv[1] == "window":
            def cancel_window(signum, _frame):
                raise RunCancelled(signum)
            for signum in (signal.SIGTERM, signal.SIGINT):
                signal.signal(signum, cancel_window)
            return window(sys.argv[2], sys.argv[3], *map(float, sys.argv[4:7]))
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
  echo "  ./scripts/test.sh <quick|full|pr|inner>"
  echo "  ./scripts/test.sh quick [--evidence-dir <absolute-directory>]"
  echo "                         [--window-budget <seconds>] [--quiet-seconds <seconds>]"
  echo "                         [--probe-interval <seconds>]"
  echo ""
  echo "SCOPES:"
  echo "  quick:  ctest (unit-correctness|composition-correctness|parity|golden-analytic)"
  echo "          + fast e2e (pytest -n auto)"
  echo "          + gui_test correctness pool (--fixed-dt)"
  echo "          + optional native Windows build/ctest leg, in parallel (quick only)"
  echo "  full:   quick + gui_test real-timing pool"
  echo "  pr:     full + shared-lib freshness check + slow e2e"
  echo "  inner:  iteration-time fast path — reads the current diff (merge-base..worktree),"
  echo "          derives the affected test layers, and runs only those plus the four"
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
  echo "                               pr scope trusts it and never rebuilds."
  echo ""
  echo "quick/full/pr configure and incrementally build static test targets before running."
  echo "Cold trees default to Release; existing static trees retain their build type."
  echo "inner builds when its derived layers need binaries; docs-only remains build-free."
  echo "pr also ensures the shared flavor is fresh for slow e2e."
  echo "Real-timing on a busy developer machine is best-effort, not a timing calibration."
  echo ""
  echo "QUICK SAFETY NET (full/pr/inner unchanged):"
  echo "  Before native tests/e2e/GUI: wait for a sustained-low-load window."
  echo "  Defaults: budget 600s per wait, quiet 120s, sample every 5s."
  echo "  Busy: load5 >= logical CPUs, ALL external CPU >= half-machine capacity,"
  echo "  or another gui_test. Unknown samples reset the quiet interval."
  echo "  Test red: preserve the log, wait for a window, retry the identical layer once."
  echo "  No window / red again / cancelled execution: SUSPENDED (exit 2), rerun required."
  echo "  Build/precondition failure: FAIL (exit 1). Complete requested run: PASS (exit 0)."
  echo "  No load-based pool shrinkage, failure attribution or signature matching."
  echo "  Explicit CI/headless GUI exclusions remain visible, not full GUI closure."
  echo "  Evidence defaults to the shared git common directory's quick-gate directory;"
  echo "  source archives use build/quick-gate. Each invocation has separate logs."
  echo "  Run directories older than seven days are pruned best-effort at startup."
  echo "  Raw process snapshots are retained only at ready/exhausted/quiet-reset edges."
}

die() {
  printf 'test.sh: %s\n' "$1" >&2
  if [[ ${SCOPE:-} == quick && -n ${QUICK_RUN} ]]; then
    record_layer precondition FAIL 0 "$1"
    finish_win_leg
    print_summary quick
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
  if [[ ${SCOPE:-} == quick ]]; then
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
  if ! quick_wait_window win-quick-leg.before; then
    local note="no load window; rerun required"
    if [[ ${QUICK_CANCELLED} -ne 0 ]]; then note="cancelled during execution; rerun required"; fi
    record_layer win-quick-leg SUSPENDED 0 "${note}"
    QUICK_STOP=1
    return 2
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
    printf 'quick: Windows leg red; original logs retained; waiting before single retry\n'
    if ! quick_wait_window win-quick-leg.retry; then break; fi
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
  if [[ ${suspended} -ne 0 || ( $1 == quick && ${QUICK_CANCELLED} -ne 0 ) ]]; then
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
  if [[ $1 != quick ]]; then print_summary_body "$@"; return $?; fi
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

gui_skip_reason() {
  if [[ -n ${LUMICE_SKIP_GUI_TESTS:-} ]]; then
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
  if [[ ${pool} == fixed ]]; then
    run_layer "${name}" "$GUI_TEST_BIN" --fixed-dt --filter "-perf_test,-revert_repushes_server_display_state,-zorder_priority_persists_across_rerun,-gpu_color_class_overflow,-run_after_analysis_renders_gpu,-survey_overview_shows_dispersion_and_profile,-map_region_shows_the_class_map_and_takes_the_pick,-point_inspector_shows_the_point_fiber_and_the_path,-refined_payload_sample_follows_curve_globe_and_trace,-analyze_full_chain_one_session,-internal_reflection_trace_from_the_real_consumer,-refused_class_names_the_refusal_and_keeps_the_witness,-refused_class_blockades_nothing,-narrow_column_clipped_rows_keep_their_entities,-analyze_result_carries_across_scale_tiers,-profile_rows_highlight_and_draw_on_the_map,-support_edge_layers_share_one_stroke_and_gate_independently,-inner_edge_object_selects_from_text_and_arc" --no-user-config
  else
    run_layer "${name}" "$GUI_TEST_BIN" --filter "perf_test,revert_repushes_server_display_state,zorder_priority_persists_across_rerun,gpu_color_class_overflow,run_after_analysis_renders_gpu,survey_overview_shows_dispersion_and_profile,verdict_anchor_hover_and_toggle_on_the_map,support_edge_layers_share_one_stroke_and_gate_independently,map_region_shows_the_class_map_and_takes_the_pick,point_inspector_shows_the_point_fiber_and_the_path,refined_payload_sample_follows_curve_globe_and_trace,analyze_full_chain_one_session,internal_reflection_trace_from_the_real_consumer,refused_class_names_the_refusal_and_keeps_the_witness,refused_class_blockades_nothing,narrow_column_clipped_rows_keep_their_entities,analyze_result_carries_across_scale_tiers,profile_rows_highlight_and_draw_on_the_map,inner_edge_object_selects_from_text_and_arc" --no-user-config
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
  run_layer build cmake --build build/cmake_build/static --parallel --target \
    Lumice LumiceGUI unit_correctness_test capi_header_self_containment_test \
    parity_test golden_analytic_test gui_unit_test composition_correctness_test gui_test \
    || return $?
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
# Shared library (pr scope only)
# ---------------------------------------------------------------------------

# Read — not copied — out of test/e2e/capi_runner.py, because that is the code
# which actually loads the library: a copy is a second source of truth that goes stale
# silently. A stale copy fails in the worst direction, deciding "missing" or
# "fresh" by looking somewhere the slow e2e layer never loads from, and
# reporting success either way. BUILD_TYPE is ours to supply: the shell knows
# how its static tree was configured, while lib_candidates() defaults to
# Release — see the non-Release warning in ensure_shared_lib.
SHARED_LIB_CANDIDATES=""

read_shared_lib_candidates() {
  local out bad
  out=$(python3 -c '
import sys
from pathlib import Path
sys.path.insert(0, ".")
from test.e2e.capi_runner import lib_candidates
for p in lib_candidates(Path("."), sys.argv[1]):
    print(p)
' "${BUILD_TYPE}") || die "shared-lib candidates: could not read test/e2e/capi_runner.py::lib_candidates via python3 — the pr scope cannot tell which library the slow e2e layer would load"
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
# here without the preflight the pr scope does — an empty candidate list would
# otherwise read as "library not found", which is a wrong answer that looks like
# a normal one.
shared_lib_candidates() {
  [[ -n ${SHARED_LIB_CANDIDATES} ]] \
    || die "shared_lib_candidates called before read_shared_lib_candidates — no candidate list to search"
  printf '%s\n' "${SHARED_LIB_CANDIDATES}"
}

find_shared_lib() {
  local c
  while IFS= read -r c; do
    if [[ -f ${c} ]]; then
      printf '%s' "${c}"
      return 0
    fi
  done <<EOF
$(shared_lib_candidates)
EOF
  return 1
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
shared_lib_stale_reason() { # lib
  local ref=$1 newer
  # The stamp only ever moves the reference point forward, never back.
  if [[ -f ${SHARED_STAMP} && ${SHARED_STAMP} -nt ${ref} ]]; then ref=${SHARED_STAMP}; fi
  newer=$(find src CMakeLists.txt cmake/CPM.cmake -newer "${ref}" -print 2>/dev/null | head -1)
  [[ -n ${newer} ]] && printf 'stale (%s is newer)' "${newer}"
}

ensure_shared_lib() {
  local lib reason
  if [[ -n ${LUMICE_LIB:-} ]]; then
    if [[ -f ${LUMICE_LIB} ]]; then
      skip_layer shared-lib "LUMICE_LIB=${LUMICE_LIB} — caller-supplied, not rebuilt"
      return 0
    fi
    record_layer shared-lib FAIL 0 "LUMICE_LIB=${LUMICE_LIB} does not exist"
    return 1
  fi

  if [[ ${BUILD_TYPE} != Release ]]; then
    printf 'test.sh: warning: BUILD_TYPE is %s, but capi_runner.py::_find_lib() calls\n' "${BUILD_TYPE}" >&2
    printf '         lib_candidates() with its Release default, anchoring its first candidate on\n' >&2
    printf '         build/Release/shared/lib — a non-Release shared build may not be the library\n' >&2
    printf '         the slow e2e layer actually loads.\n' >&2
  fi

  lib=$(find_shared_lib) || lib=""
  if [[ -z ${lib} ]]; then
    reason="missing"
  else
    reason=$(shared_lib_stale_reason "${lib}")
    if [[ -z ${reason} ]]; then
      skip_layer shared-lib "${lib} is present and fresh"
      return 0
    fi
  fi

  printf '\ntest.sh: shared library %s — rebuilding with ./scripts/build.sh -sj %s\n' \
    "${reason}" "${BUILD_TYPE_LOWER}"
  run_layer shared-lib ./scripts/build.sh -sj "${BUILD_TYPE_LOWER}"
  local rc=$?
  annotate_last_layer "${reason}"
  if [[ ${rc} -eq 0 ]]; then
    # Only after the build succeeded, and only if it produced something to vouch
    # for: a build that leaves no library behind must not be recorded as fresh.
    if find_shared_lib > /dev/null; then
      : > "${SHARED_STAMP}" || printf 'test.sh: warning: could not write %s\n' "${SHARED_STAMP}" >&2
    else
      annotate_last_layer "build succeeded but no liblumice_testapi found in any candidate path"
      rc=1
      LAYER_STATUS[$(( ${#LAYER_STATUS[@]} - 1 ))]=FAIL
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
  quick|full|pr) ;;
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

if [[ ${SCOPE} == quick ]]; then
  shift
  while [[ $# -gt 0 ]]; do
    [[ $# -ge 2 ]] || die "quick: option needs a value: $1"
    case "$1" in
      --evidence-dir)
        [[ $2 == /* ]] || die "quick: --evidence-dir must be absolute"
        QUICK_EVIDENCE_ROOT=$2 ;;
      --window-budget|--quiet-seconds|--probe-interval)
        [[ $2 =~ ^[1-9][0-9]*$ && ${#2} -le 6 ]] || die "quick: seconds must be a positive integer (at most six digits)"
        case "$1" in
          --window-budget) QUICK_WINDOW_BUDGET=$2 ;;
          --quiet-seconds) QUICK_QUIET_SECONDS=$2 ;;
          --probe-interval) QUICK_PROBE_INTERVAL=$2 ;;
        esac ;;
      *) die "quick: unknown option: $1" ;;
    esac
    shift 2
  done
  [[ ${QUICK_QUIET_SECONDS} -le ${QUICK_WINDOW_BUDGET} ]] || die "quiet interval exceeds wait budget"
  quick_init
fi

if [[ $# -gt 1 ]]; then
  shift
  printf 'test.sh: unexpected extra arguments: %s\n\n' "$*" >&2
  usage >&2
  exit "${EXIT_USAGE}"
fi

detect_build_type
check_pytest_addopts
# Resolve before any layer runs, so a
# read failure costs nothing already spent. Only the pr scope consults it.
if [[ ${SCOPE} == pr ]]; then
  preflight_pytest_slow_pools
  SHARED_LIB_CANDIDATES=$(read_shared_lib_candidates) || exit $?
fi

printf 'test.sh: scope=%s  build_type=%s  flavor=static\n' "${SCOPE}" "${BUILD_TYPE}"

start_win_leg
if ! build_static_tests; then
  finish_win_leg
  print_summary "${SCOPE}"
  exit $?
fi
if [[ ${SCOPE} == quick ]]; then
  if [[ ${QUICK_STOP} -eq 0 ]]; then layer_ctest; fi
  if [[ ${QUICK_STOP} -eq 0 ]]; then layer_fast_e2e || QUICK_STOP=1; fi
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


