#!/bin/zsh
# CD image -> extracted files -> generated C -> native binary. Needs: python3 + capstone, cmake, SDL3.
set -e
cd "${0:A:h}"
[[ -f extracted/WIPEGAME.EXE ]] || python3 -I tools/iso_extract.py CD/WipeO.bin extracted >/dev/null
python3 tools/recomp.py extracted/WIPEGAME.EXE gen extra_entries.txt
python3 tools/recomp.py extracted/MOVIE.EXE gen
cmake -S . -B build >/dev/null
cmake --build build -j
