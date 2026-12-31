#!/bin/bash
set -eu
mkdir -p bin obj
tar xf upstream.tar.gz
g++ -std=c++23 -DSCANNER_VERSION="\"$(cat hyprway*/VERSION)\"" hyprway*/src/main.cpp -lpugixml -o scanner
python3 patch.py
cd xdg-desktop-portal-hyprland-1.5.0
../scanner --client --wayland-enums /usr/share/wayland/wayland.xml protocols/
for p in protocols/*.xml ../hyprland-pro*/protocols/hyprland-{global-shortcuts,toplevel-export,toplevel-mapping,input-capture,workspace-image-capture-source}-v1.xml /usr/share/wayland-protocols/{stable/linux-dmabuf/linux-dmabuf-v1,unstable/xdg-output/xdg-output-unstable-v1,staging/{ext-foreign-toplevel-list,ext-image-copy-capture,ext-image-capture-source,ext-workspace}/*-v1}.xml; do ../scanner --client "$p" protocols/; done
export deps="wayland-client libpipewire-0.3 libspa-0.2 libdrm uuid gbm hyprlang hyprutils sdbus-c++ json-c"
find src protocols -name '*.cpp' | xargs -P"${JOBS:-3}" -n1 bash -c 'g++ -O2 -std=c++23 -DXDPH_VERSION=\"1.5.0\" -fpermissive -Wno-narrowing -I.. -Isrc -Iprotocols $(pkg-config --cflags $deps) -c "$0" -o "../obj/${0//\//_}.o"'
g++ ../obj/*.o $(pkg-config --libs $deps) -o ../bin/xdg-desktop-portal-hyprland
g++ -I.. -std=c++23 -O2 hyprland-share-picker/{main,Picker,PickerData,RegionPicker}.cpp $(pkg-config --cflags --libs hyprtoolkit hyprutils libdrm json-c) -o ../bin/hyprland-share-picker
