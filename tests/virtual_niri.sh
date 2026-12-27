#!/usr/bin/env bash
set -euo pipefail
build_dir="$(realpath "${1:-build/desktop}")"
base="$(mktemp -d /tmp/pp-niri-XXXXXXXX)"
trap 'rm -rf -- "$base"' EXIT
mkdir -m700 "$base"/{run,config,cache,data,home}
export HOME="$base/home" XDG_RUNTIME_DIR="$base/run" XDG_CONFIG_HOME="$base/config" XDG_CACHE_HOME="$base/cache" XDG_DATA_HOME="$base/data"
export QT_QPA_PLATFORM=wayland QT_NO_XDG_DESKTOP_PORTAL=1 GIO_USE_VFS=local LIBGL_ALWAYS_SOFTWARE=1
unset NIRI_SOCKET DISPLAY XAUTHORITY WAYLAND_SOCKET XDG_ACTIVATION_TOKEN AT_SPI_BUS_ADDRESS
export XDG_CURRENT_DESKTOP=niri
export WAYLAND_DISPLAY=pp-outer
echo 'layout { gaps 0; }' > "$base/niri.kdl"
dbus-run-session -- bash -euo pipefail -c '
    base="$1"
    build_dir="$2"
    QT_QPA_PLATFORM=offscreen KWIN_COMPOSE=O2 kwin_wayland --virtual --no-lockscreen --width 1920 --height 1080 --socket "$WAYLAND_DISPLAY" > "$build_dir/virtual-outer.log" 2>&1 &
    compositor=$!
    nested=
    trap '\''kill "$compositor" ${nested:+"$nested"} 2>/dev/null || true; wait "$compositor" ${nested:+"$nested"} 2>/dev/null || true'\'' EXIT
    for ((i=0; i<150; i++)); do [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] && break; kill -0 "$compositor"; sleep .02; done
    [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]]
    niri -c "$base/niri.kdl" > "$build_dir/virtual-niri.log" 2>&1 &
    nested=$!
    for ((i=0; i<150; i++)); do [[ -S "$XDG_RUNTIME_DIR/wayland-1" ]] && break; kill -0 "$nested"; sleep .02; done
    export WAYLAND_DISPLAY=wayland-1
    [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]]
    PP_PRIVATE_NIRI_TEST=1 "$build_dir/pointer-niri-test"
' nested-niri "$base" "$build_dir"
