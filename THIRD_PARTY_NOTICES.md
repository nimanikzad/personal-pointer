# Third-party notices

## Windows and macOS preview

The desktop previews dynamically link Qt 6.11.3 and include Qt libraries, plugins and their dependencies. The application MIT license does not cover those components. License texts accompany each candidate in `licenses/`. Qt libraries may be replaced with compatible builds. Users may modify the libraries and reverse engineer the application for debugging those modifications. Rebuild and re-sign modified bundles as needed.

- [Qt Base 6.11.3 corresponding source, including third-party notices](https://download.qt.io/official_releases/qt/6.11/6.11.3/submodules/qtbase-everywhere-src-6.11.3.tar.xz) · [Mirrors and checksums](https://download.qt.io/official_releases/qt/6.11/6.11.3/submodules/qtbase-everywhere-src-6.11.3.tar.xz.mirrorlist) · [Qt licensing guidance](https://www.qt.io/development/open-source-lgpl-obligations)
- Both published desktop ZIPs use the unmodified Qt Base 6.11.3 kits in [the SDK installer](scripts/ci-qt.py). The Windows build uses MSVC x64. The macOS kit includes arm64 and x86_64. The source archive above has SHA-256 `46de0710b594945a5d446ae44354daa386141c6903c53781b2ca547bc62f8f8f`.
- [GNU LGPLv3](packaging/licenses/LGPL-3.0-only.txt) and [GNU GPLv3](packaging/licenses/GPL-3.0-only.txt) accompany the builds. To relink, build a compatible Qt kit from source, set `QT_ROOT_DIR` to its installation prefix, put its `bin` directory first on PATH and use the [platform build and packaging commands](docs/RELEASE.md#native-builds). Use a fresh build directory. The macOS packaging script applies an ad hoc signature to the rebuilt bundle.

## Linux

Personal Pointer on Linux uses system libraries. The Fedora bundle contains the application, its own artwork, helpers and documentation. It does not bundle the Qt, KDE, libei, Wayland or xkbcommon shared libraries, Firefox, fonts or other desktop applications.

- Qt Core, Gui, Widgets and DBus are used by the application. Qt Test is used by the tests. See [Qt's open source licensing guidance](https://www.qt.io/development/open-source-lgpl-obligations) and [Qt source releases](https://download.qt.io/official_releases/qt/).
- KDE [LayerShellQt](https://invent.kde.org/plasma/layer-shell-qt) and [KGlobalAccel](https://invent.kde.org/frameworks/kglobalaccel) provide surface and shortcut integration.
- [libei and libeis](https://gitlab.freedesktop.org/libinput/libei) provide emulated pointer input and the test peer. [Wayland](https://gitlab.freedesktop.org/wayland/wayland) and [libxkbcommon](https://xkbcommon.org/) supply native display and keyboard interfaces.
- The [virtual pointer protocol XML](protocols/wlr-virtual-pointer-unstable-v1.xml), copyright © 2019 Josef Gajdusek, includes the original license in full. It was sourced from the protocol copy distributed with [Neru](https://github.com/y3owk1n/neru) and is used to generate Wayland client bindings. The complete protocol notice accompanies the binary.
- AT-SPI, KWin, the desktop portal, the niri compositor and system fonts are provided by the user's environment. Product names identify compatible software and sources of inspiration. No affiliation is implied.

The project's MIT license covers its own work. Each dependency retains its own terms. Check the notices and corresponding source for the specific packages being distributed if a downstream package includes shared libraries.
