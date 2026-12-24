#!/bin/sh
# The game's music (GPL-3.0), made light enough for the console: mono, 32 kHz.
# Usage: tools/convert_music.sh <Mindustry checkout>
set -e
mkdir -p romfs/music
for name in menu launch land game1 game2 game3 game4 game5 game6 game7 game8 game9 fine boss1 boss2; do
    ffmpeg -y -v error -i "$1/core/assets/music/$name.ogg" -map_metadata -1 -vn -ac 1 -ar 32000 -c:a libvorbis -q:a 1 "romfs/music/$name.ogg"
done
