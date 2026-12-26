#!/bin/sh
# Packs the built game into mindustry-3ds.cia, for the HOME menu. Run from the project folder after "make".
# Needs makerom (github.com/3DSGuy/Project_CTR) and bannertool; set MAKEROM and BANNERTOOL if not in PATH.
set -e
: "${MAKEROM:=makerom}" "${BANNERTOOL:=bannertool}"
"$BANNERTOOL" makebanner -i cia/banner.png -a cia/banner.wav -o build/banner.bnr
"$MAKEROM" -f cia -o mindustry-3ds.cia -target t -exefslogo -elf mindustry-3ds.elf -rsf cia/app.rsf \
    -icon mindustry-3ds.smdh -banner build/banner.bnr
