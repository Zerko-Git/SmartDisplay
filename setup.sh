#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if (( EUID == 0 )); then
    echo "Run setup as your desktop user" >&2
    exit 1
fi
if command -v pacman >/dev/null; then
    packages=(gcc pkgconf python tar clang pugixml wayland wayland-protocols
              qt6-base libdrm mesa libepoxy util-linux-libs pipewire pipewire-audio
              libpipewire pipewire-pulse wireplumber libpulse hyprlang hyprutils
              hyprtoolkit sdbus-cpp json-c xdg-desktop-portal)
    if ! systemctl --user cat xdg-desktop-portal-hyprland.service >/dev/null 2>&1; then
        packages+=(xdg-desktop-portal-hyprland)
    fi
    missing=()
    for package in "${packages[@]}"; do
        pacman -Q "$package" >/dev/null 2>&1 || missing+=("$package")
    done
    if (( ${#missing[@]} )); then
        sudo pacman -S --needed "${missing[@]}"
    fi
fi
python3 -m unittest discover tests
./build.sh
./install.sh
