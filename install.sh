#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
base="$HOME/.local/lib/smartdisplay"
cli="$HOME/.local/bin/smartdisplay"
conf="$HOME/.config/smartdisplay/config.json"
unit="$HOME/.config/systemd/user/xdg-desktop-portal-hyprland.service.d/zzz-smartdisplay.conf"
audio="$HOME/.config/systemd/user/smartdisplay-audio.service"
if [[ ${1:-} == --uninstall ]]; then
    [[ -f "$base/.installed" ]] || { echo "No managed install"; exit 1; }
    if [[ -f "$audio" ]] && cmp -s smartdisplay-audio.service "$audio"; then
        systemctl --user disable --now smartdisplay-audio.service
        rm -f -- "$audio"
    fi
    rm -f -- "$unit" "$cli" "$base"/bin/{hyprland-share-picker,xdg-desktop-portal-hyprland,smart-stream} "$base"/{compositor.frag,.installed,.audio}
    rmdir "$base/bin" "$base" 2>/dev/null || true
    systemctl --user daemon-reload
    echo "Removed. Settings retained. Log out and back in to switch portals."
    exit
fi
[[ $# == 0 ]] || exit 2
if [[ ! -f "$base/.installed" && ( -e "$cli" || -e "$unit" || -e "$base" ) ]]; then
    echo "Existing unmanaged files. Refusing to overwrite." >&2
    exit 1
fi
for dep in pw-loopback pactl python3 systemctl; do
    command -v "$dep" >/dev/null || { echo "Missing $dep" >&2; exit 1; }
done
if [[ -e "$audio" && ! -f "$base/.audio" ]] && ! cmp -s smartdisplay-audio.service "$audio"; then
    echo "Unmanaged audio service" >&2
    exit 1
fi
for exe in xdg-desktop-portal-hyprland hyprland-share-picker smart-stream; do
    test -x "build/bin/$exe" || { echo "Run ./build.sh first"; exit 1; }
    deps=$(ldd -r "build/bin/$exe")
    if grep -Eq 'not found|undefined symbol' <<<"$deps"; then echo "$deps" >&2; exit 1; fi
done
mkdir -p "$base/bin" "$(dirname "$cli")" "$(dirname "$conf")" "$(dirname "$unit")"
for exe in xdg-desktop-portal-hyprland hyprland-share-picker smart-stream; do
    if cmp -s "build/bin/$exe" "$base/bin/$exe"; then continue; fi
    install -m755 "build/bin/$exe" "$base/bin/$exe.new"
    mv -f "$base/bin/$exe.new" "$base/bin/$exe"
done
install -m644 build/compositor.frag "$base/"
install -m755 smartdisplay "$cli"
./smartdisplay _init
install -m644 smartdisplay-audio.service "$audio"
touch "$base/.audio"
printf '[Service]\nExecStart=\nExecStart=%%h/.local/lib/smartdisplay/bin/xdg-desktop-portal-hyprland\n' >"$unit"
touch "$base/.installed"
systemctl --user daemon-reload
systemctl --user enable smartdisplay-audio.service
systemctl --user restart smartdisplay-audio.service
echo "Installed. Existing streams stay active. Log out and back in to switch portals."
