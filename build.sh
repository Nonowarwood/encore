#!/bin/sh
# ENcore's images, from source:   ./build.sh            (both models)
#                                 ./build.sh 512m       (one: 512m or 8g)
# Needs arm-none-eabi-gcc in the PATH, make and Python 3. Then: build/<board>/*.IMG
cd "$(dirname "$0")" || exit 1
command -v arm-none-eabi-gcc > /dev/null || { echo "arm-none-eabi-gcc isn't in your PATH: https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads"; exit 1; }
N=$( (nproc || sysctl -n hw.ncpu) 2> /dev/null | head -1)
one() {
  mkdir -p build
  printf '%s: ' "$1"
  if make -j"${N:-4}" BOARD="$1" REVERSE_LISTS=1 SORTIE="build/$1" cfw-img > "build/$1.log" 2>&1
  then ls "build/$1"/*.IMG; else echo "failed, see build/$1.log"; exit 1; fi
}
if [ $# -ge 1 ]; then one "$1"; else for b in 512m 8g; do one $b; done; fi
