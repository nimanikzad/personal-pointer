# Personal Pointer on Linux

[English overview](../README.md) · [راهنمای فارسی لینوکس](LINUX.fa.md) · [Windows and macOS](NATIVE.md)

## Linux desktops

| Feature | KDE Plasma Wayland | niri |
| --- | --- | --- |
| Six bands, classic grid, keyboard map | Yes | Yes, one supported display |
| Free movement, drag, scroll | Yes | Yes |
| Two-digit hints | KWin and AT-SPI | Unavailable |
| Activation | Shortcuts, tray or Settings | [niri bindings](../packaging/niri.kdl), tray or Settings |
| Pointer access | Desktop portal with optional restore | Explicit enable for each run |
| Start at login | Motion and shortcuts | Optional niri startup line |

The primary target is **Fedora 44 on KDE Wayland**. niri support is experimental. Use a single unrotated monitor on niri. The niri backend also handles the vertically flipped nested test display. If the display arrangement changes, enable control again. With other Wayland desktops, only the embedded practice diagram is supported. X11 is unsupported.

## Run the Fedora 44 x86-64 bundle

Check the archive against the `SHA256SUMS` supplied with your build before extracting. Inside the extracted directory, try the executable directly.

```sh
./bin/personal-pointer --preview --no-shortcuts
```

Press **Esc** to close the overlay. Run `./bin/personal-pointer` again to show Settings. Use **Quit** before installing or switching builds. The desktop service allows only one instance per user session. If libraries are missing, install the Fedora packages for Qt 6.11, Qt Wayland, LayerShellQt, KF6 GlobalAccel, libei, Wayland and xkbcommon. The build uses system libraries and includes no Qt runtime.

For a per-user install, with `~/.local/bin` on your desktop session's PATH, run the following from the bundle.

```sh
python3 install.py install
~/.local/bin/personal-pointer
```

The installer never needs sudo. Use `python3 install.py upgrade` to back up files replaced by an update under `~/.local/state/personal-pointer/`. It leaves your preferences, keymap and portal grants alone. To build from source instead, see [CONTRIBUTING.md](../CONTRIBUTING.md).

## Daily use on Linux

Choose **Enable control** when you want real clicks. KDE can ask whether to remember access. The tray menu lets you choose a mode, pause, open Settings or quit. Closing Settings leaves the app running. Use **Revoke access** to remove a saved KDE grant or **Stop control** to end a temporary session.

| Action | Keys |
| --- | --- |
| Selected grid on KDE | **Meta + Alt + Space** if no ISO mapping is detected, or the optional **ISO key** below |
| Click | In six bands, type a three-letter code. **Enter** or **Space** clicks at the pointer |
| Fine adjustment | Hold the last key and tap arrows. **Shift** with an arrow steps 8 logical pixels |
| Right-click or move only | Hold **Shift** or **Alt**, respectively, when pressing the final key |
| Undo or exit | **Backspace** or **Esc** |
| Enter free movement | On KDE, tap **Ctrl** alone. On niri use your configured `--free` binding |
| Move the pointer | **I J K L** for up, left, down and right, or use the arrow keys. Release to stop |
| Click in free movement | **Enter** clicks immediately at the current position. Tap twice quickly for a double-click. **Shift + Enter** right-clicks |
| Speed | **A** for precision. Tap a direction twice within 240 ms and hold the second press for double speed |
| Click and drag | **Space** for left, **R** for right, **E** for middle. Hold a button while moving to drag |
| Navigation and scroll | **Q / W** for back / forward. **M , . /** scroll up, down, left, right |
| Number hints on KDE | Tap **Shift** alone and type **00–99** on the number row or keypad. Change pages with **Tab** or **Shift + Tab** |

In free movement, both Enter keys work before you move and after you stop. A held Enter sends one click. Two taps send two independent clicks, so the target application applies its normal double-click speed and distance. Free movement stays active after a click while the overlay has focus. Press **Esc** to exit without another click. Once closed, Enter goes to your app.

A modifier tap lasts at most 280 ms. Either side works on supported KWin versions. Turn either shortcut off in **Motion and shortcuts**. Some windows expose few or no accessible controls. Use the grid there. Window movement or an obscured target can cancel a hint click. The six-band grid uses the primary screen. Hints use KWin's active output.

### Optional single-key grid on KDE

On an ISO keyboard, the extra key between left Shift and Z can become a dedicated grid key in every configured layout. This takes over the character normally typed there. Skip this step if you need that character. Enable keyboard layouts and custom options in KDE first. The helper uses Python 3.10+, KDE configuration tools and libxkbcommon with support for user `evdev.post` rules.

```sh
python3 "$HOME/.local/share/personal-pointer/chapehzad.py" enable
```

Sign out and back in to load the mapping. The helper only edits the signed-in user's keyboard options and XKB snippets. The key near Enter remains independent. To undo the change use the same command with `disable` and sign back in. The ISO shortcut, tray, command line, **Open grid**, preview and both practice views use the layout selected in **Appearance and grid**.

### niri

Start the app and choose **Enable control**. If you open free movement without access, Settings focuses that button. Press **Space** to enable control for this run, then press your shortcut again.

For an ISO keyboard whose extra key between left Shift and Z emits `less`, the optional ISO example pairs the bare key for the grid with **Ctrl + that key** for free movement. This takes over the bare key. Press the shortcut once and release both keys before moving. Use the same shortcut to exit. **Ctrl** remains available for typing shortcuts.

Copy the desired lines from [packaging/niri.kdl](../packaging/niri.kdl) into your existing bindings, check conflicts and run `niri validate`. The standard example uses **Mod + Alt + Space** for the grid and **Mod + Alt + F** for free movement. If a key is already mapped to F24, you can use **F24** alone. The KDE keymap helper does not configure niri. See [niri's binding reference](https://niri-wm.github.io/niri/Configuration:-Key-Bindings.html).

### Command line

| Option | Effect |
| --- | --- |
| No arguments | Show or reopen Settings |
| `--preview` / `--preview-hints` | Try the selected grid or KDE hints without clicking |
| `--grid` / `--free` | Toggle the selected grid or free movement. Without access, the grid opens in practice and free movement shows Settings |
| `--background` | Start in the tray |
| `--no-shortcuts` | Skip KDE shortcut registration when starting a new instance |
| `--status` / `--quit` | Check the running instance or close it |

## Remove on Linux

Disable autostart, revoke any saved access and quit from the tray. Undo the optional ISO key mapping or niri bindings if you enabled them. From the same extracted bundle, run `python3 install.py uninstall`. The installer removes only matching files. Existing preferences, edited files and upgrade backups stay in your home directory. [Storage locations](../SECURITY.md) are listed separately.
