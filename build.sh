#!/bin/zsh
# CD image -> extracted files -> generated C -> native binary. Needs: python3 + capstone, cmake, SDL3.
set -e
cd "${0:A:h}"; source tools/common.sh
generate
cmake -S . -B $WORK/build -DGEN_DIR=$GEN >/dev/null
cmake --build $WORK/build -j
