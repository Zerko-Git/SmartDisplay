#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/bin build/wl
wayland-scanner client-header /usr/share/wayland-protocols/stable/linux-dmabuf/linux-dmabuf-v1.xml build/wl/dma.h
cp src/compositor.frag build/
g++ -std=c++23 -fPIC -Isrc -Ibuild tests/test_effects.cpp -o build/bin/test-effects $(pkg-config --cflags --libs Qt6Core wayland-client epoxy gbm libdrm)
WAYLAND_DISPLAY=invalid LIBGL_ALWAYS_SOFTWARE=1 build/bin/test-effects
