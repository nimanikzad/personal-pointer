# Personal Pointer

**Control the mouse from your keyboard.** Type a three-key address to move, then click the center or choose one of nine points. Your fingers can stay on the home row, even when you switch between English and Persian.

[راهنمای فارسی](docs/README.fa.md) · [Privacy and permissions](SECURITY.md) · [Build and test](CONTRIBUTING.md) · [Changelog](CHANGELOG.md)

## Windows and macOS preview · 2.4.0-rc1

This is a test candidate. The Windows x64 and universal macOS builds share the Linux grid, movement engine, local settings and bilingual practice UI. Native desktop testing and publisher signing remain open. Keep your installed stable build until the candidate is verified on your system.

| Platform | Grid | Free movement |
| --- | --- | --- |
| Windows x64 | `Ctrl + Alt + G` | `Ctrl + Alt + F` |
| macOS 13+ · Apple Silicon and Intel | `Control + Option + G` | `Control + Option + F` |

Try practice before enabling pointer control. In free movement, press **Shift + Space** for a double-click. The overlay closes if another window takes keyboard focus. KDE numbered hints and Linux-specific shortcut bindings are not included in these ports.

[Windows and Mac guide](docs/NATIVE.md) · [راهنمای فارسی ویندوز و مک](docs/NATIVE.fa.md) · [Build and release checks](docs/RELEASE.md)

![The top four rows of the six-band grid](docs/images/grid.png)

## Try it in 20 seconds

1. Open **Personal Pointer**. Choose the six-band layout and select the practice keyboard. This exercise works without pointer permission.
2. Type **F G L** one at a time. The first key selects a band, the second a row, and the third a column. Click any dot to set another goal. The displayed keys change at each step.
3. With the default settings, release **J** to simulate a click on the left. Press **Enter** to repeat. Try **Full-screen practice** when you are ready to read the actual codes.

<p>
  <img src="docs/images/control.png" width="48%" alt="Practice in the dark theme, with the third band highlighted">
  <img src="docs/images/preferences.png" width="48%" alt="Light theme with color, sizing and opacity preferences">
</p>

The full grid has 45 columns and 23 rows. In live control, the third key moves the pointer to the middle of the addressed cell without clicking. **Enter** clicks there, **Shift + Enter** right-clicks, and **Esc** closes the overlay and leaves the pointer in place. Enter is local to the active overlay. It works normally in your next app.

To refine a selection, use a letter or its matching digit. The three rows follow the numeric keypad. The number row and keypad work with Num Lock on or off.

| Position | Physical keys | Digits |
| --- | --- | --- |
| Top | `U I O` | `7 8 9` |
| Middle | `J K L` | `4 5 6` |
| Bottom | `M , .` | `1 2 3` |

By default, a point key moves on press and clicks once on release. Hold it to refine with the arrow keys. For manual confirmation, turn off **Click on release of a point key** in **Appearance and grid**. The overlay stays open for adjustments or another point. Use **Enter** to click or **Esc** to finish without a click. **Shift + point** and **Alt + point** explicitly request a right-click or movement only in either setting. Practice never moves the pointer.

![The fine target and the larger map next to it](docs/images/point.png)

## Make it yours

Settings are saved locally as you change them. **Ctrl + 1** through **Ctrl + 4** open each section. **Ctrl + Tab** and **Ctrl + Shift + Tab** cycle between them.

- **Pointer control** shows your current access and a safe practice keyboard. Only enable pointer control when you want to interact with other apps.
- **Appearance and grid** offers system, light and dark themes, five accent colors and three grid layouts. Adjust six-band text size (80–130%) and label background opacity (50–100%). The live preview shows dark and bright backgrounds. Text size is capped to fit each cell.
- **Motion and shortcuts** lets you set regular speed (160–900 logical px/s) and precision speed (30–150), and turn off double-tap acceleration. Click inside the test field and reach all three circles with the arrow keys or **I J K L**. Hold **A** for precision and press **Enter** to reset the test. The field never moves the desktop pointer. Each Reset button restores only its own appearance or motion settings.
- **Key guide** opens with **Ctrl + F**. Search by action or key in the current interface language. The globe in the sidebar switches between English and Persian.

## Linux desktops

| Feature | KDE Plasma Wayland | niri |
| --- | --- | --- |
| Six bands, classic grid, keyboard map | Yes | Yes, one supported display |
| Free movement, drag, scroll | Yes | Yes |
| Two-digit hints | KWin and AT-SPI | Unavailable |
| Activation | Shortcuts, tray or Settings | [niri bindings](packaging/niri.kdl), tray or Settings |
| Pointer access | Desktop portal with optional restore | Explicit enable for each run |
| Start at login | Motion and shortcuts | Optional niri startup line |

The primary target is **Fedora 44 on KDE Wayland**. niri support is experimental. Use a single unrotated monitor on niri. The niri backend also handles the vertically flipped nested test display. If the display arrangement changes, enable control again. With other Wayland desktops, only the embedded practice diagram is supported. X11 is unsupported.

## Run the Fedora 44 x86-64 bundle

Check the archive against the published `SHA256SUMS` before extracting. Inside the extracted directory, try the executable directly.

```sh
./bin/personal-pointer --preview --no-shortcuts
```

Press **Esc** to close the overlay. Run `./bin/personal-pointer` again to show Settings. Use **Quit** before installing or switching builds. The desktop service allows only one instance per user session. If libraries are missing, install the Fedora packages for Qt 6.11, Qt Wayland, LayerShellQt, KF6 GlobalAccel, libei, Wayland and xkbcommon. The build uses system libraries and includes no Qt runtime.

For a per-user install, with `~/.local/bin` on your desktop session's PATH, run the following from the bundle.

```sh
python3 install.py install
~/.local/bin/personal-pointer
```

The installer never needs sudo. Use `python3 install.py upgrade` to back up files replaced by an update under `~/.local/state/personal-pointer/`. It leaves your preferences, keymap and portal grants alone. To build from source instead, see [CONTRIBUTING.md](CONTRIBUTING.md).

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

Copy the desired lines from [packaging/niri.kdl](packaging/niri.kdl) into your existing bindings, check conflicts and run `niri validate`. The standard example uses **Mod + Alt + Space** for the grid and **Mod + Alt + F** for free movement. If a key is already mapped to F24, you can use **F24** alone. The KDE keymap helper does not configure niri. See [niri's binding reference](https://niri-wm.github.io/niri/Configuration:-Key-Bindings.html).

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

Disable autostart, revoke any saved access and quit from the tray. Undo the optional ISO key mapping or niri bindings if you enabled them. From the same extracted bundle, run `python3 install.py uninstall`. The installer removes only matching files. Existing preferences, edited files and upgrade backups stay in your home directory. [Storage locations](SECURITY.md) are listed separately.

## License and credits

Personal Pointer is offered under the [MIT license](LICENSE). See [third-party notices](THIRD_PARTY_NOTICES.md). The project was inspired by hands-on use of Mouseless and Neru. It uses its own selection engine, overlays and controls.
