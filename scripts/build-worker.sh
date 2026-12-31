#!/bin/bash
set -eu
mkdir -p bin wl
test -d xdg-desktop-portal-hyprland-1.5.0 || tar xf upstream.tar.gz
function generate {
 wayland-scanner client-header "$1" wl/"$2".h
 wayland-scanner private-code "$1" wl/"$2".c
 gcc -c wl/"$2".c -o wl/"$2".o
}
generate xdg-desktop-portal-hyprland-1.5.0/protocols/wlr-screencopy-unstable-v1.xml copy
generate /usr/share/wayland-protocols/unstable/xdg-output/xdg-output-unstable-v1.xml layout
generate /usr/share/wayland-protocols/stable/linux-dmabuf/linux-dmabuf-v1.xml dma
g++ -fPIC -std=c++23 -O2 -fpermissive -DQT_NO_KEYWORDS stream.cpp wl/*.o -o bin/smart-stream $(pkg-config --cflags --libs Qt6Core Qt6Network libpipewire-0.3 wayland-client epoxy gbm libdrm)
