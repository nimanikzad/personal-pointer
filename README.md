<p align="center">
  <img src="packaging/icons/128.png" width="82" alt="Personal Pointer app icon">
</p>

<h1 align="center">Personal Pointer</h1>

<p align="center">
  <strong>Use your keyboard as a mouse on Linux, Windows and macOS</strong>
</p>

<p align="center">
  <a href="docs/README.fa.md" lang="fa" dir="rtl" title="راهنمای فارسی، دانلود و آموزش نصب"><img src="docs/images/persian-guide.svg" width="344" alt="راهنمای فارسی"></a>
</p>

<p align="center">
  <strong><a href="https://github.com/nimanikzad/personal-pointer/releases/tag/v2.4.0-rc1">Download 2.4.0-rc1</a></strong> · Windows x64 · macOS Universal · Fedora 44
</p>

Personal Pointer is a free, open-source tool for pointing, clicking, dragging and scrolling without leaving the keyboard. Type the three-letter code over a button to move the pointer to it. Press <kbd>Enter</kbd> to click, or pick one of nine finer points. For continuous movement, use <kbd>I</kbd> <kbd>J</kbd> <kbd>K</kbd> <kbd>L</kbd> or the arrow keys.

Grid shortcuts follow physical key positions, so they stay the same when you switch between English and Persian. You can practice without granting mouse access.

[Get started](#get-started) · [Keyboard grid](#how-the-keyboard-grid-works) · [Mouse shortcuts](#mouse-shortcuts) · [Privacy](SECURITY.md) · [Changelog](CHANGELOG.md)

<p align="center">
  <img src="docs/images/control.png" width="48%" alt="Keyboard practice with the F band highlighted in the six-band grid">
  <img src="docs/images/preferences.png" width="48%" alt="Light theme with controls for grid layout, letter size and label opacity">
</p>

## Get started

Choose your download and open the setup guide for your desktop. This [release candidate](https://github.com/nimanikzad/personal-pointer/releases/tag/v2.4.0-rc1) is for testing. Compare the archive with [SHA256SUMS](https://github.com/nimanikzad/personal-pointer/releases/download/v2.4.0-rc1/SHA256SUMS) before unpacking it.

| Download | Setup | Open the grid | Free movement |
| --- | --- | --- | --- |
| [Windows x64 · ZIP](https://github.com/nimanikzad/personal-pointer/releases/download/v2.4.0-rc1/personal-pointer-2.4.0-rc1-windows-x64.zip) | [Windows](docs/NATIVE.md) | `Ctrl + Alt + G` | `Ctrl + Alt + F` |
| [macOS 13+ · Universal ZIP](https://github.com/nimanikzad/personal-pointer/releases/download/v2.4.0-rc1/personal-pointer-2.4.0-rc1-macos-universal.zip) | [Apple Silicon and Intel](docs/NATIVE.md) | `Control + Option + G` | `Control + Option + F` |
| [Fedora 44 x86-64 · TAR.GZ](https://github.com/nimanikzad/personal-pointer/releases/download/v2.4.0-rc1/personal-pointer-2.4.0-rc1-fedora44-x86_64.tar.gz) | [KDE Plasma on Wayland](docs/LINUX.md) | `Meta + Alt + Space` or the optional ISO key | Tap `Ctrl` alone |
| [Fedora 44 x86-64 · TAR.GZ](https://github.com/nimanikzad/personal-pointer/releases/download/v2.4.0-rc1/personal-pointer-2.4.0-rc1-fedora44-x86_64.tar.gz) | [niri](docs/LINUX.md#niri) | `Mod + Alt + Space` | `Mod + Alt + F` |

**Before you run it** · Windows needs the [Microsoft x64 C++ runtime](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist). The Windows executable is unsigned. The Mac app is ad hoc signed and has no Apple notarization. If a download is blocked, keep your system protections enabled. The Fedora build uses system libraries.

KDE Plasma on Wayland is the primary Linux target. Tap <kbd>Shift</kbd> to show numbered hints on controls that expose accessibility information. Type a two-digit number to click. Experimental niri support uses the [example bindings](packaging/niri.kdl) on one unrotated display. X11 is unsupported.

### Try a click without moving your mouse

1. In **Appearance and grid**, choose **Six bands**. In **Pointer control**, focus the practice keyboard.
2. Press <kbd>F</kbd> <kbd>G</kbd> <kbd>L</kbd> in sequence. The first key picks the vertical band, the second picks the row, and the third picks a column within that band.
3. Press <kbd>J</kbd> to choose the middle-left point. With the default settings, releasing the key completes a simulated click. Press <kbd>Enter</kbd> to practice again.

Choose **Enable control** only when you're ready for real clicks. Try the same sequence over an empty document. To move without clicking, press <kbd>Esc</kbd> after the third key.

## How the keyboard grid works

The six bands start with **S D F J K L**. The grid has 45 columns and 23 rows, giving you 1,035 addresses. Read the three-letter code over your target and type it. You don't need to memorize the rows.

![Four rows of keyboard addresses across the S, D, F, J, K and L bands](docs/images/grid.png)

The third key moves the cursor to the center of the selected cell. For a small button, choose a point from this 3 × 3 map. You can use the number row or a numeric keypad, including with Num Lock off.

| Position | Physical keys, left to right | Digits |
| --- | --- | --- |
| Top | `U I O` | `7 8 9` |
| Middle | `J K L` | `4 5 6` |
| Bottom | `M , .` | `1 2 3` |

![A fine selection over the target with an enlarged nine-point key guide](docs/images/point.png)

Hold the point key and tap the arrows for pixel adjustments. Release the key to click. Prefer to confirm every click yourself? Turn off **Click on release of a point key** and use <kbd>Enter</kbd> when ready. <kbd>Shift</kbd> with a point key right-clicks. <kbd>Alt</kbd> with a point key moves without clicking.

## Mouse shortcuts

| In free movement | Keys |
| --- | --- |
| Up, left, down, right | `I J K L` or arrow keys |
| Slow down for precision | Hold `A` |
| Move faster | Tap a direction twice within 240 ms and hold the second press |
| Click at the current position | `Enter` |
| Right-click | `Shift + Enter` |
| Double-click | `Shift + Space` on Windows and Mac, two quick `Enter` presses on Linux |
| Drag | Hold `Space` while moving |
| Scroll up, down, left, right | `M` · `,` · `.` · `/` |
| Exit without another click | `Esc` |

On Windows and macOS, a focus change closes the overlay. It may end a drag early. Reopen the mode to continue. When the overlay is closed, Enter works normally in the active app.

## Preferences and privacy

- Use the globe in the sidebar to switch between English and فارسی. The **Key guide** is searchable in both languages.
- Choose a theme, accent color and grid style. Adjust six-band label size and opacity, or tune normal and precision speeds in the practice area.
- Practice works without pointer access. Control is opt-in. Pause or quit from the tray or menu bar. The app has no telemetry or account system. See [permissions and local storage](SECURITY.md) for what each desktop allows and how to revoke access.

## Development

[Download the release source](https://github.com/nimanikzad/personal-pointer/releases/download/v2.4.0-rc1/personal-pointer-2.4.0-rc1-source.tar.gz) or [get the current source ZIP](https://github.com/nimanikzad/personal-pointer/archive/refs/heads/main.zip). For a development checkout, use Git.

```sh
git clone https://github.com/nimanikzad/personal-pointer.git
cd personal-pointer
```

Build from the extracted folder or checkout on [Fedora 44](CONTRIBUTING.md#fedora-44), [Windows x64](docs/RELEASE.md#windows-powershell) or [macOS](docs/RELEASE.md#macos).

Personal Pointer is written in C++20 and Qt 6. See the latest test runs for [Fedora](https://github.com/nimanikzad/personal-pointer/actions/workflows/ci.yml) and [Windows and macOS](https://github.com/nimanikzad/personal-pointer/actions/workflows/native.yml). Platform adapters use Wayland, Win32 and macOS APIs. The [build guide](CONTRIBUTING.md) covers the source layout, isolated Linux desktop tests and prerequisites. The [release checklist](docs/RELEASE.md) explains how to verify the native packages.

Found a problem? [Open a bug report](https://github.com/nimanikzad/personal-pointer/issues/new/choose) with your OS, keyboard layout, display scaling and the shortest sequence that reproduces it. Leave out passwords, tokens and screenshots of private windows.

Created by [Nima Nikzad](https://github.com/nimanikzad). The grid grew out of keeping both hands on the home row while switching between Persian and English. Mouseless and Neru inspired the project.

[MIT license](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
