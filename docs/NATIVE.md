# Personal Pointer for Windows and macOS

[راهنمای فارسی](NATIVE.fa.md) · [English overview](../README.md) · [Linux](LINUX.md)

**2.4.0-rc1 · Preview for testing.** These builds use the same grid, movement engine, practice area, appearance controls and Persian/English interface as the Linux application.

| | Windows x64 | macOS 13+ on Apple Silicon and Intel |
| --- | --- | --- |
| Open or close the grid | Ctrl + Alt + G | Control + Option + G |
| Start or stop free movement | Ctrl + Alt + F | Control + Option + F |
| Settings | Tray icon or launch the app again | Menu bar icon |
| Stop | Pause or quit from the tray | Pause or quit from the menu bar |

## Before your first click

Check the archive against the SHA256SUMS supplied with the same build. A checksum catches a changed download. It cannot identify the publisher by itself. These previews have no trusted publisher certificate. If the operating system blocks a build, leave its protections enabled and wait for a signed release.

- **Windows** · Extract the entire ZIP into a new folder and run `personal-pointer.exe` there as a normal user. Keep the DLLs and plugin folders beside it. The MinGW preview includes its runtime. MSVC builds from Actions require the current [Microsoft x64 C++ runtime](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist).
- **macOS** · Extract the ZIP in Finder. Move **Personal Pointer.app** to Applications before granting access. Start it and use practice first. This test bundle carries an ad hoc signature. It has no Developer ID or Apple notarization.
- In **Pointer control**, try **F G L** and then **J** in the practice diagram. The practice area and full-screen preview never click. Select **Enable control** for real input. On macOS review the Accessibility prompt. If needed, enable Personal Pointer in **System Settings → Privacy & Security → Accessibility**, then choose **Enable control** again. The app requires a deliberate enable action on each launch. The macOS system grant can outlast the app.

## Quick exercise

1. Put a harmless window under the cursor. Open the grid and release the shortcut. Press F, G and L in order. The pointer moves to the center cell without clicking. Press Esc to leave it there.
2. Repeat the address and press Enter to click the center, or Shift + Enter to right-click. To select one of the nine finer positions, use **U I O / J K L / M , .**, the number row or the keypad. The default is to click when the point key is released. You can change this under **Appearance and grid**.
3. Enter free movement. Move with **I J K L** or the arrows. Hold **A** to slow down. Tap a direction twice and hold the second press to accelerate. **Enter** clicks the current position, **Shift + Enter** right-clicks and **Shift + Space** sends a full double-click. You can click before moving. Use **M** and **comma** for vertical scrolling.
4. **Esc** exits without another click. Losing keyboard focus also closes the overlay and releases a held button. If a click brings a different application to the foreground, enter free movement again. A drag that changes focus may stop early. Desktop shortcuts in other programs may conflict. The app reports occupied shortcuts and keeps its Settings buttons available.

The overlay uses the display under the cursor. Free movement stays inside that display. The extra ISO key, bare modifier taps, KDE numbered hints and KDE login controls are Linux integrations. The new ports leave normal keyboard layouts and the ISO key alone. Windows may reject actions that target an elevated process. Do not run this application as administrator.

## Remove

Quit from the tray or menu bar. Remove the extracted program folder or the Mac app. On macOS remove its Accessibility entry in System Settings. Preferences are kept in the current user's Qt settings and application-data directories. No system service or input driver is installed.
