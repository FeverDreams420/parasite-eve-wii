#!/bin/sh
# Builds parasite-eve-wii.dol. Needs devkitPro with the wii-dev packages.
#   Windows: C:/devkitPro/msys2/usr/bin/bash platform/wii/build.sh
#   -j N  parallel compiles (default 3)    -k  carry on past errors
#   Other arguments go to CMake.
set -e
jobs=3 keep=
while :; do
    case $1 in
        -j) jobs=$2; shift 2 ;;
        -k) keep=-k; shift ;;
        *) break ;;
    esac
done
PATH=/usr/bin:$PATH
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export DEVKITPPC=${DEVKITPPC:-$DEVKITPRO/devkitPPC}
cd "$(dirname "$0")/../.."
mkdir -p build-wii/tmp      # the Windows compiler needs a writable temp folder
if command -v cygpath >/dev/null; then TMP=$(cygpath -m "$PWD/build-wii/tmp"); else TMP=$PWD/build-wii/tmp; fi
export TMP TEMP="$TMP" TMPDIR="$TMP"
# The Windows compiler writes C:/ paths into its .d files, which msys make cannot read,
# so header dependencies come from CMake's own scanner.
cmake -S . -B build-wii -G "Unix Makefiles" -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/Wii.cmake" \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_DEPENDS_USE_COMPILER=OFF "$@"
make -C build-wii --no-print-directory -j"$jobs" $keep
