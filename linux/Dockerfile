# Build tools for linux.sh: Ubuntu 22.04 (glibc 2.35), so the result runs on that and anything newer; SDL3 as a static library, and the AppImage start-up code.
# Clang for the C code: the first game's engine needs guaranteed tail calls, which this Ubuntu's gcc 11 lacks.
# cmake -E tar: Ubuntu's own tar uses a system call that Rosetta lacks.
FROM ubuntu:22.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
  build-essential clang-15 cmake ninja-build pkg-config curl ca-certificates squashfs-tools desktop-file-utils \
  libwayland-dev libwayland-bin wayland-protocols libxkbcommon-dev libdecor-0-dev libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
  libpipewire-0.3-dev libpulse-dev libasound2-dev libudev-dev libdbus-1-dev \
  xvfb xauth libgl1-mesa-dri libglx-mesa0 libegl-mesa0
RUN set -e; cd /tmp; curl -fsSL -o sdl.tar.gz https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz; \
  echo "9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3  sdl.tar.gz" | sha256sum -c; cmake -E tar xf sdl.tar.gz; \
  cmake -S SDL3-3.4.18 -B b -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF; \
  ninja -C b install; cp SDL3-3.4.18/LICENSE.txt /usr/local/share/SDL3-LICENSE.txt; rm -rf /tmp/*
RUN set -e; curl -fsSL -o /usr/local/share/runtime https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64; \
  echo "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d  /usr/local/share/runtime" | sha256sum -c
ENV CC=clang-15
