#!/usr/bin/env bash
set -euo pipefail

build_dir="$(realpath "${1:-build/desktop}")"
qa_dir="$(mktemp -d /tmp/pointer-qa-XXXXXXXX)"
trap 'rm -rf -- "$qa_dir"' EXIT
mkdir -m 700 "$qa_dir"/{run,config,cache,data,home}
export HOME="$qa_dir/home"
export XDG_CURRENT_DESKTOP=KDE
export GIO_USE_VFS=local
unset DISPLAY XAUTHORITY WAYLAND_SOCKET NIRI_SOCKET XDG_ACTIVATION_TOKEN
export XDG_RUNTIME_DIR="$qa_dir/run"
export XDG_CONFIG_HOME="$qa_dir/config"
export XDG_CACHE_HOME="$qa_dir/cache"
export XDG_DATA_HOME="$qa_dir/data"
export WAYLAND_DISPLAY=pointer-test
export QT_QPA_PLATFORM=wayland
export QT_NO_XDG_DESKTOP_PORTAL=1
export PP_PORTAL_TEST_PRIVATE_BUS=1
export PP_TEST_VIRTUAL_KDE=1
export QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1
unset AT_SPI_BUS_ADDRESS
test_dir="$(dirname "$(realpath "$0")")"
if [[ "${PP_VIRTUAL_NO_KEYMAP:-0}" != 1 ]]; then
    cp -a "$test_dir/../packaging/xkb" "$XDG_CONFIG_HOME/xkb"
fi

# Authorize only the test peer in the isolated KDE application registry.
mkdir "$XDG_DATA_HOME/applications"
cat > "$XDG_DATA_HOME/applications/local.nima.PersonalPointer.Test.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Personal Pointer Test Peer
Exec="$build_dir/pointer-portal-test"
X-KDE-Wayland-Interfaces=org_kde_kwin_fake_input
EOF

cat > "$XDG_CONFIG_HOME/kxkbrc" <<'EOF'
[Layout]
LayoutList=us,ir
Options=grp:alt_shift_toggle,nbsp:zwnj2,personal_pointer:chapehzad
ResetOldOptions=true
Use=true
VariantList=,winkeys
EOF
cat > "$XDG_CONFIG_HOME/kglobalshortcutsrc" <<'EOF'
[local.nima.PersonalPointer]
ToggleGrid=Shift,none,Grid
ToggleFree=Control,none,Free
EOF
cat > "$XDG_CONFIG_HOME/kcminputrc" <<'EOF'
[Keyboard]
NumLock=1
EOF

dbus-run-session -- bash -euo pipefail -c '
    build_dir="$1"
    test_dir="$2"
    shift 2
    export PP_TEST_HINT_FIXTURES="$test_dir"
    QT_QPA_PLATFORM=offscreen KWIN_COMPOSE=O2 kwin_wayland --virtual --no-lockscreen \
        --width 3840 --height 1080 --scale "${PP_VIRTUAL_SCALE:-1}" --socket "$WAYLAND_DISPLAY" > "$build_dir/virtual-kwin.log" 2>&1 &
    compositor=$!
    /usr/libexec/at-spi-bus-launcher --launch-immediately --a11y=1 > "$build_dir/virtual-a11y.log" 2>&1 &
    accessibility=$!
    registry=
    trap '"'"'kill "$compositor" "$accessibility" ${registry:+"$registry"} 2>/dev/null || true; wait "$compositor" "$accessibility" ${registry:+"$registry"} 2>/dev/null || true'"'"' EXIT
    for ((attempt=0; attempt<100; attempt++)); do
        [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] && break
        kill -0 "$compositor"
        sleep .03
    done
    read -r type quoted_address < <(busctl --user call org.a11y.Bus /org/a11y/bus org.a11y.Bus GetAddress)
    [[ "$type" == s ]]
    address="${quoted_address:1:-1}"
    [[ "$address" == unix:path="$XDG_RUNTIME_DIR"/* ]]
    AT_SPI_BUS_ADDRESS="$address" /usr/libexec/at-spi2-registryd > "$build_dir/virtual-registry.log" 2>&1 &
    registry=$!
    for ((attempt=0; attempt<100; attempt++)); do
        busctl --address="$address" --quiet status org.a11y.atspi.Registry > /dev/null 2>&1 && break
        kill -0 "$registry"
        sleep .03
    done
    [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]]
    if [[ "${PP_VIRTUAL_SCALE:-1}" != 1 ]]; then
        kscreen-doctor "output.1.scale.$PP_VIRTUAL_SCALE"
    fi
    for ((attempt=0; attempt<100; attempt++)); do
        busctl --user --quiet status org.a11y.Bus > /dev/null 2>&1 && break
        kill -0 "$accessibility"
        sleep .03
    done
    if (( $# )); then
        "$build_dir/pointer-portal-test" "$@" 2> "$build_dir/virtual-input.log"
        exit
    fi
    "$build_dir/pointer-portal-test" homeGridLifecycle desktopInputLifecycle arrowMovementLifecycle trayDisableReleasesPointer nativeShortcutsLifecycle desktopHintsLifecycle desktopHintProviders \
        2> "$build_dir/virtual-input.log"
    python3 "$test_dir/kde_smoke.py" "$build_dir/personal-pointer" --cycles 75 --log "$build_dir/virtual-app.log"
' virtual-kde "$build_dir" "$test_dir" "${@:2}"
