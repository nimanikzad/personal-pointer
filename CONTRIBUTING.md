# Building Personal Pointer

[راهنمای فارسی ساخت برنامه](docs/BUILD.fa.md) · [English overview](README.md)

For Windows and macOS follow the [native build and test guide](docs/RELEASE.md). The remaining instructions cover Linux. Use a Wayland desktop for interactive testing. A normal CTest run only needs the offscreen Qt platform and a private D-Bus session. The desktop target uses C++20, Qt 6.11 or later, CMake 3.24 or later, a C compiler for the generated Wayland client protocol, and Ninja.

## Fedora 44

```sh
sudo dnf install gcc gcc-c++ cmake ninja-build pkgconf-pkg-config \
  qt6-qtbase-devel qt6-qtwayland layer-shell-qt-devel kf6-kglobalaccel-devel \
  wayland-devel libxkbcommon-devel libei-devel libeis-devel dbus-daemon \
  desktop-file-utils python3 google-noto-sans-fonts google-noto-sans-mono-fonts

cmake --preset desktop
cmake --build --preset desktop --parallel
ctest --preset desktop --output-on-failure
desktop-file-validate packaging/local.nima.PersonalPointer.desktop
python3 tests/test_keymap.py
cmake --install build/desktop --prefix "$PWD/build/staged" --strip
python3 tests/test_install.py build/staged
```

To install this staged build, copy `packaging/user_install.py` to `build/staged/install.py` and run `python3 build/staged/install.py install`. Keep the staged directory to uninstall. For development, run `build/desktop/personal-pointer --preview --no-shortcuts`. On systems with existing matching runtime libraries, `-DPP_SDK=/path/to/sysroot` can supply extracted Fedora header packages when configuring.

For the selection and movement logic alone, use `cmake --preset core`, `cmake --build --preset core` and `ctest --preset core --output-on-failure`. The core target needs only Qt Core and Qt Test in addition to the C++ build tools.

## Test desktop integrations

The offscreen portal suite deliberately skips compositor-only cases. The commands below exercise them on a private KWin with disposable test data. They need KWin Wayland, kscreen-doctor, systemd's busctl, AT-SPI, GTK 3 with Python GObject, Firefox, Mesa software rendering and optionally niri. Unprivileged user and network namespaces must be available for these offline commands.

```sh
unshare --user --map-current-user --net bash tests/virtual_kde.sh
PP_VIRTUAL_SCALE=1.25 unshare --user --map-current-user --net bash tests/virtual_kde.sh
PP_VIRTUAL_NO_KEYMAP=1 unshare --user --map-current-user --net \
  bash tests/virtual_kde.sh build/desktop nativeShortcutsWithOldKeymap
unshare --user --map-current-user --net bash tests/virtual_niri.sh
```

KDE tests pair real KWin shortcut routing and AT-SPI fixtures with a simulated portal and an EIS peer. The niri suite starts inside virtual KWin, checks where a real virtual-pointer event arrives, and verifies that exiting while dragging releases the button. These tests do not certify a particular physical monitor, keyboard, authentication dialog or distribution.

To render synthetic previews without capturing a user's desktop, create a directory and set `PP_TEST_SCREENSHOTS` to its absolute path when running `QT_QPA_PLATFORM=offscreen build/desktop/pointer-settings-test`. The images in the README come from that test. The separate `pointer-live-overlay-test` can request a real grant and inject input. Only run it manually in a dedicated, disposable KDE session.

## Code map

- `app/policy/` maps physical keys to grid rectangles, interprets modifier taps, orders numeric codes and integrates pointer speed.
- `app/Controller.cpp` owns the active mode, focus, timeouts, pending click and drag lifecycle.
- `app/kde/` handles KGlobalAccel, the desktop portal, EIS, window snapshots and accessible targets.
- `app/native/` implements Windows and macOS shortcut registration, pointer output and launch behavior.
- `app/wayland/` implements the opt-in niri backend.
- `app/ui/` contains native Qt Widgets settings, the practice board and the transparent overlay.
- `packaging/` contains the desktop entry, keyboard helper, sample niri bindings, install helper, window script and icon artwork.

When contributing, include a regression test for behavioral changes. Keep new strings in both languages and verify the RTL layout. Test focus loss, cancellation and permission refusal before adding a new action. Do not add personal profiles, screen recordings of private data or portal tokens to commits.

## Release process

Use a clean local Git checkout. Run `bash scripts/package.sh` on Fedora 44 x86-64. The script exports the current commit, builds that export and runs the offline unit suites. It writes source and binary archives and their checksums to a new directory under `dist/`. Run the desktop suites above on the exported tree before distributing it. Review dependencies, licenses and changes in permissions at each release. No script publishes anything.
