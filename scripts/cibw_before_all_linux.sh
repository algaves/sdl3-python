#!/bin/sh
set -eu

if command -v apk >/dev/null 2>&1; then
  apk add --no-cache \
    cmake ninja \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
    libxfixes-dev libxi-dev libxtst-dev libxkbcommon-dev \
    wayland-dev wayland-protocols mesa-dev libdrm-dev \
    alsa-lib-dev pulseaudio-dev dbus-dev \
    libpng-dev freetype-dev
elif command -v dnf >/dev/null 2>&1; then
  dnf install -y \
    cmake \
    libX11-devel libXext-devel libXrandr-devel libXcursor-devel \
    libXfixes-devel libXi-devel libXtst-devel libxkbcommon-devel \
    wayland-devel wayland-protocols-devel \
    mesa-libEGL-devel mesa-libGL-devel mesa-libgbm-devel libdrm-devel \
    alsa-lib-devel pulseaudio-libs-devel dbus-devel \
    libpng-devel freetype-devel
else
  yum install -y \
    cmake3 \
    libX11-devel libXext-devel libXrandr-devel libXcursor-devel \
    libXfixes-devel libXi-devel libXtst-devel libxkbcommon-devel \
    wayland-devel wayland-protocols-devel \
    mesa-libEGL-devel mesa-libGL-devel mesa-libgbm-devel libdrm-devel \
    alsa-lib-devel pulseaudio-libs-devel dbus-devel \
    libpng-devel freetype-devel
  ln -sf /usr/bin/cmake3 /usr/local/bin/cmake
fi
