#!/bin/sh
# ENcore's images, from source:   ./build.sh            (all four)
#                                 ./build.sh 512m en    (one: 512m or 8g, en or fr)
# Needs arm-none-eabi-gcc in the PATH, make and Python 3. Then: build/<board>-<language>/*.IMG
cd "$(dirname "$0")" || exit 1
command -v arm-none-eabi-gcc > /dev/null || { echo "arm-none-eabi-gcc isn't in your PATH: https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads"; exit 1; }
N=$( (nproc || sysctl -n hw.ncpu) 2> /dev/null | head -1)
one() {
  mkdir -p build
  printf '%s, %s: ' "$1" "$2"
  if make -j"${N:-4}" BOARD="$1" LANGUE="$2" REVERSE_LISTS=1 SORTIE="build/$1-$2" cfw-img > "build/$1-$2.log" 2>&1
  then ls "build/$1-$2"/*.IMG; else echo "failed, see build/$1-$2.log"; exit 1; fi
}
if [ $# -ge 2 ]; then one "$1" "$2"; else for b in 512m 8g; do for l in en fr; do one $b $l; done; done; fi
