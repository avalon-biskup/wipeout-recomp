#!/bin/zsh
# Build Wipeout-x86_64.AppImage for 64-bit Linux (made for Ubuntu 26.04), game data and SDL3 included. Needs Docker, able to run linux/amd64.
set -e
cd "${0:A:h}"; source tools/common.sh
need_out _LINUX; generate
docker build --platform linux/amd64 -q -t wipeout-linux - < linux/Dockerfile >/dev/null
L=$WORK/linux; mkdir -p $L; sips -s format png -z 256 256 app/AppIcon.icns --out $L/wipeout.png >/dev/null
A="$OUT/Wipeout-x86_64.AppImage"
COPYFILE_DISABLE=1 tar --no-xattrs --exclude .DS_Store -cf - CMakeLists.txt runtime linux CD -C $WORK gen extracted -C $L wipeout.png |
  docker run --rm -i --platform linux/amd64 wipeout-linux bash -c "$(<linux/package.sh)" > $L/new
[[ -s $L/new ]]; chmod 755 $L/new; mv $L/new "$A"
echo "built $A"
