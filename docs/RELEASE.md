# Desktop release checklist

[2.4.0-rc1](https://github.com/nimanikzad/personal-pointer/releases/tag/v2.4.0-rc1) is a public pre-release for testing. Stable releases still require the checks below. The native workflow has read-only repository permissions and creates artifacts only.

## Native builds

Use a clean checkout, CMake 3.24 or newer, Qt 6.11.3 Desktop with Widgets and Test, and Python 3. On Windows use the x64 MSVC Qt kit with Visual Studio 2022 or 2026 and the matching CMake generator. For VS 2026 use CMake 4.2 or later. On Mac use the universal Qt kit and Xcode with the macOS SDK. Put Qt's bin directory on PATH and set QT_ROOT_DIR to the kit.

### Windows PowerShell

```powershell
cmake -S . -B build/native -A x64 "-DCMAKE_PREFIX_PATH=$env:QT_ROOT_DIR"
cmake --build build/native --config Release --parallel
ctest --test-dir build/native -C Release --output-on-failure --no-tests=error
./scripts/windows.ps1
```

### macOS

```sh
cmake -S . -B build/native -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT_ROOT_DIR" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build/native --parallel
ctest --test-dir build/native --output-on-failure --no-tests=error
bash scripts/macos.sh
```

Both scripts package into a fresh `dist/native` directory and rerun the deployed app with `--self-test`. This renders both languages and checks the grid and default disabled state. It does not post input or require an Accessibility grant.

## Isolated desktop tests

The hosted workflow also builds a separate test executable on disposable Windows and Apple Silicon runners. It opens the native overlay, checks bilingual practice, routes synthetic physical key events to the focused Qt window, selects keypad 4, reopens the grid and cancels it. On Windows the test checks OS hit testing over its own window before exercising real left and right button delivery. It never requests macOS Accessibility. The desktop test is disabled in ordinary builds. A passing job does not establish behavior with a physical keyboard, another app or mixed-DPI displays.

## Candidate verification

1. In GitHub Actions, run **Windows and macOS candidates** on the reviewed commit, or use the exact version tag. Pushing to `main` also starts both workflows. Review the separate Fedora workflow on the same commit. The Windows and Apple Silicon builds and the Intel test of the same universal app must succeed before the combined archive job runs. Download the **release-candidates** artifact, check its SHA256SUMS and confirm the source commit. A universal binary still needs an actual run on each architecture.
2. On clean machines with no Qt development kit, extract the archive and run the full [keyboard exercise](NATIVE.md). Record the OS version and CPU, keyboard layout, scale, shortcut conflicts, pause/quit, uninstall and results. Try English and Persian, two displays with different scaling, Num Lock on and off, a failed or revoked permission, and focus loss. Check drag separately. Verify the overlay never posts an extra click after exit. Test against harmless windows only.
3. Review third-party notices, corresponding sources and the Qt deployment for the specific binaries. Check user-facing strings, including the release suffix in CMake and Windows version resources. Never upload local caches, test profiles, logs, credentials or signing keys.
4. For a trusted public build, sign Windows with an authorized signing identity and verify Authenticode. Sign the Mac frameworks, plugins and app in dependency order with a Developer ID Application identity and hardened runtime. Notarize, staple, check with codesign and Gatekeeper, then repackage and retest. Recalculate SHA256SUMS **after** signing, notarization and final packaging. Never publish a candidate under a stable label.

### Official references

- [Windows deployment with Qt](https://doc.qt.io/qt-6/windows-deployment.html)
- [macOS deployment with Qt](https://doc.qt.io/qt-6/macos-deployment.html)
- [SignTool](https://learn.microsoft.com/en-us/windows/win32/seccrypto/signtool)
- [Apple notarization](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution)
