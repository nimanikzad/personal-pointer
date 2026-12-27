# Third-party notices

## Windows and macOS preview

The desktop previews dynamically link Qt 6.11.3 and include Qt libraries, plugins and their dependencies. The application MIT license does not cover those components. License texts accompany each candidate in `licenses/`. Qt libraries may be replaced with compatible builds. Users may modify the libraries and reverse engineer the application for debugging those modifications. Rebuild and re-sign modified bundles as needed.

- [Qt 6.11.3 submodule sources and notices](https://download.qt.io/official_releases/qt/6.11/6.11.3/submodules/) · [Qt licensing guidance](https://www.qt.io/development/open-source-lgpl-obligations)
- The local Windows preview uses [Fedora MinGW Qt](https://packages.fedoraproject.org/pkgs/mingw-qt6-qtbase/mingw64-qt6-qtbase/). See `licenses/windows-libraries.txt` in that preview for the binary and source RPM names. The MSVC workflow uses a different Qt kit.
- The local Mac preview uses the Qt macOS universal kit. See the Qt Base component inventory supplied alongside it.

Before public release, review the exact shipped dependencies and supply the required corresponding sources, notices and relinking information for that build.

## Linux

Personal Pointer on Linux uses system libraries. The Fedora bundle contains the application, its own artwork, helpers and documentation. It does not bundle the Qt, KDE, libei, Wayland or xkbcommon shared libraries, Firefox, fonts or other desktop applications.

- Qt Core, Gui, Widgets and DBus are used by the application. Qt Test is used by the tests. See [Qt's open source licensing guidance](https://www.qt.io/development/open-source-lgpl-obligations) and [Qt source releases](https://download.qt.io/official_releases/qt/).
- KDE [LayerShellQt](https://invent.kde.org/plasma/layer-shell-qt) and [KGlobalAccel](https://invent.kde.org/frameworks/kglobalaccel) provide surface and shortcut integration.
- [libei and libeis](https://gitlab.freedesktop.org/libinput/libei) provide emulated pointer input and the test peer. [Wayland](https://gitlab.freedesktop.org/wayland/wayland) and [libxkbcommon](https://xkbcommon.org/) supply native display and keyboard interfaces.
- The [virtual pointer protocol XML](protocols/wlr-virtual-pointer-unstable-v1.xml), copyright © 2019 Josef Gajdusek, includes the original license in full. It was sourced from the protocol copy distributed with [Neru](https://github.com/y3owk1n/neru) and is used to generate Wayland client bindings. The complete protocol notice accompanies the binary.
- AT-SPI, KWin, the desktop portal, the niri compositor and system fonts are provided by the user's environment. Product names identify compatible software and sources of inspiration. No affiliation is implied.

The project's MIT license covers its own work. Each dependency retains its own terms. Check the notices and corresponding source for the specific packages being distributed if a downstream package includes shared libraries.
