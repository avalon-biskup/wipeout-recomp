#!/bin/zsh
# Build Wipeout-x86_64.AppImage for 64-bit Linux (Ubuntu 22.04 or newer), SDL3 included: the launcher, which asks for the user's own copy of each game, and the engines of the three games.
# "./linux.sh editor" makes Wipeout_Track_Editor-x86_64.AppImage instead, game data included. Needs Docker, able to run linux/amd64.
set -e
cd "${0:A:h}"; source tools/common.sh
need_out _LINUX; generate
docker build --platform linux/amd64 -q -t wipeout-linux - < linux/Dockerfile >/dev/null
L=$WORK/linux; mkdir -p $L; N=Wipeout icon=AppIcon; [[ $1 == editor ]] && N=Wipeout_Track_Editor icon=EditorIcon
sips -s format png -z 256 256 app/$icon.icns --out $L/wipeout.png >/dev/null
if [[ $1 == editor ]]; then ln -sfn $DISC $L/CD; send=(editor-pc tracks -C $WORK gen extracted -C $L CD); else known_programs launcher-pc/gamedata.cpp; generate_xl; launcher_files $L/launcher; send=(recomplauncher.json launcher-pc xl editor-pc/imgui/imstb_truetype.h tests/launcher-pc.cpp -C $XL gen-$^XL_GAMES -C $WORK gen -C $L launcher); fi
A="$OUT/$N-x86_64.AppImage"; [[ $1 == test ]] && A=$L/test.tar     # for tests/launcher-pc.sh
COPYFILE_DISABLE=1 tar --no-xattrs --exclude .DS_Store -Lcf - LICENSE CMakeLists.txt runtime linux $send -C $L wipeout.png |
  docker run --rm -i --platform linux/amd64 wipeout-linux bash -c "$(<linux/package.sh)" - $1 > $L/new
[[ -s $L/new ]]; chmod 755 $L/new; mv $L/new "$A"
echo "built $A"
