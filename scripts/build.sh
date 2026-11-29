#!/usr/bin/env bash
set -e

ROOT_DIR=$(cd "$(dirname "$0")/.."; pwd)
PROJ_DIR=${ROOT_DIR}

# BUILD_DIR / INSTALL_DIR / FLAVOR are all derived from -s and are
# therefore assigned *after* getopts (see the resolve_flavor_paths call below),
# not here — assigning them at the top would freeze them at the static values
# before -s has been seen.

build() {
  mkdir -p "${BUILD_DIR}"
  pushd "${BUILD_DIR}" > /dev/null
  cmake -S "${PROJ_DIR}" -B "${BUILD_DIR}" -G Ninja \
        -DCMAKE_BUILD_TYPE=$BUILD_TYPE -DBUILD_TEST=OFF \
        -DBUILD_BENCH=$BUILD_BENCH -DBUILD_GUI=$BUILD_GUI \
        -DBUILD_SHARED_LIBS=$BUILD_SHARED \
        -DCMAKE_INSTALL_PREFIX="${INSTALL_DIR}"
  cmake --build "${BUILD_DIR}" -j $MAKE_J_N
  if [[ $INSTALL_FLAG == ON ]]; then
    echo "Installing..."
    cmake --build "${BUILD_DIR}" --target install
  fi
  popd > /dev/null
}


help() {
  echo "Usage:"
  echo "  ./build.sh [-gbjksxh] <debug|release|minsizerel>"
  echo "    Executables will be installed at build/cmake_install/<flavor>,"
  echo "    where <flavor> is shared with -s and static without it. The two"
  echo "    flavors have separate build and install trees, so they coexist and"
  echo "    switching between them does not force a rebuild."
  echo "OPTIONS:"
  echo "  Product builds never build or run tests; use ./scripts/test.sh quick/full/pr."
  echo "  -g:          Build GUI application (Dear ImGui + GLFW + OpenGL)."
  echo "  -b:          Build benchmarks (Google Benchmark)."
  echo "  -j:          Build in parallel, i.e. use make -j"
  echo "  -k:          Clean build artifacts of the selected flavor only"
  echo "               (keep dependency cache). -k cleans static, -ks cleans shared."
  echo "               NOTE: this removes build/cmake_build/<flavor> and"
  echo "               build/cmake_install/<flavor>, but NOT the compiler output tree"
  echo "               build/<BUILD_TYPE>/<flavor>/. A liblumice_testapi there survives -k,"
  echo "               and it is the first thing the e2e C API loader looks for — so after"
  echo "               -k it can still load a pre-clean library. Use -x to wipe build/."
  echo "  -x:          Wipe build/ entirely — both flavors, plus the compiler output"
  echo "               tree that -k leaves behind. It does NOT clear the CPM"
  echo "               dependency-source cache, which defaults to a machine-level"
  echo "               directory outside build/ (\$HOME/.cache/lumice-cpm) shared with"
  echo "               every other clone and worktree; delete that directory by hand if"
  echo "               you really want the sources re-downloaded."
  echo "  -s:          Build shared library (default: static). Produces THREE"
  echo "               libraries: liblumice (the product C API: the lumice_*.h"
  echo "               capability headers plus the analytic capability,"
  echo "               lumice_analytic_core.h),"
  echo "               liblumice_testapi (the same objects plus the LUMICE_TEST_*"
  echo "               hooks of test/support/lumice_test_api.h) and, without CUDA,"
  echo "               liblumice_analytic (lumice_analytic.h). The pytest ctypes"
  echo "               harness loads liblumice_testapi; see test/e2e/capi_runner.py."
  echo "  -h:          Show this message."
}


# Derive every flavor-dependent path from BUILD_SHARED. Called once, after
# getopts, so -s has already been seen no matter where it appeared in the flag
# string (the reason clean_all is deferred too — see DO_CLEAN_ALL below).
resolve_flavor_paths() {
  if [[ $BUILD_SHARED == ON ]]; then
    FLAVOR=shared
  else
    FLAVOR=static
  fi
  BUILD_DIR="${ROOT_DIR}/build/cmake_build/${FLAVOR}"
  INSTALL_DIR="${ROOT_DIR}/build/cmake_install/${FLAVOR}"
}

# Cleans the selected flavor only. That narrowing is not a new feature: BUILD_DIR
# and INSTALL_DIR simply are per-flavor paths now, and -k cleans what they name.
# The other flavor's tree is left warm on purpose.
clean_all() {
  echo "Cleaning build artifacts (${FLAVOR})..."
  rm -rf "${BUILD_DIR}" "${INSTALL_DIR}"
}

# Wipes this tree's build/ only. The CPM dependency-source cache defaults to a machine-level
# directory outside build/, and is deliberately left alone: it is shared with every other clone
# and worktree on this machine, so deleting it from one of them would cost all the others a full
# re-download. Delete it by hand if that is really what you want.
clean_everything() {
  echo "Cleaning all build files (dependency source cache is shared machine-wide, left intact)..."
  rm -rf "${ROOT_DIR}/build"
}


BUILD_TYPE=Debug
BUILD_BENCH=OFF
BUILD_GUI=OFF
BUILD_SHARED=OFF
INSTALL_FLAG=OFF
MAKE_J_N=1
DO_CLEAN_ALL=OFF
DO_CLEAN_EVERYTHING=OFF

if [ $# -eq 0 ]; then
  help
  exit 0
fi

# Use getopts to parse arguments
# A POSIX variable
OPTIND=1         # Reset in case getopts has been used previously in the shell.

while getopts ":hgbjksx" opt; do
  case "$opt" in
  h)
    help
    exit 0
    ;;
  g)
    BUILD_GUI=ON
    ;;
  b)
    BUILD_BENCH=ON
    ;;
  j)
    MAKE_J_N=$(nproc 2>/dev/null) || MAKE_J_N=$(sysctl -n hw.ncpu 2>/dev/null) || MAKE_J_N=8
    ;;
  k)
    DO_CLEAN_ALL=ON
    ;;
  x)
    DO_CLEAN_EVERYTHING=ON
    ;;
  s)
    BUILD_SHARED=ON
    ;;
  *)
    printf 'build.sh: unknown option -%s\n' "${OPTARG}" >&2
    help >&2
    exit 2
    ;;
  esac
done

shift $((OPTIND-1))

# Flavor is known only now: -s may appear anywhere in the flag string (-ks vs
# -sk). Resolving inside the getopts loop would make "which flavor does -k
# clean?" depend on flag order.
resolve_flavor_paths

if [[ $DO_CLEAN_EVERYTHING == ON ]]; then
  clean_everything
fi
if [[ $DO_CLEAN_ALL == ON ]]; then
  clean_all
fi

[ "${1:-}" = "--" ] && shift

while [ ! $# -eq 0 ]; do
  case $1 in
    debug)
      BUILD_TYPE=Debug
      INSTALL_FLAG=OFF
      build
      exit 0
    ;;
    release)
      BUILD_TYPE=Release
      INSTALL_FLAG=ON
      build
      exit 0
    ;;
    minsizerel)
      BUILD_TYPE=MinSizeRel
      INSTALL_FLAG=ON
      build
      exit 0
    ;;
    *)
      help
      exit 0
    ;;
  esac
done
