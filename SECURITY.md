# Security and privacy

Personal Pointer controls the desktop pointer. A misplaced click can activate a real button. Use practice while learning. Pause control before working with sensitive prompts. Press Esc to cancel a selection, or quit the tray app to end the session.

In the six-band layout the third key moves the pointer, which may trigger hover effects in the target application. A point key clicks on release by default. Turn off automatic confirmation for more control. Press Esc while the overlay is open to cancel a pending click. A move already sent to the desktop stays in effect. In free movement, each new Enter press clicks immediately at the current position. Escape stops the mode but cannot undo an already delivered click. The application registers no global Enter shortcut.

## Windows and macOS preview

Both desktop ports start with pointer control disabled, including after a restart. The app registers two shortcuts through the OS with RegisterHotKey on Windows or RegisterEventHotKey on macOS. Normal key handling is confined to focused app windows. The ports do not install a global keyboard hook, record typed text or request screen capture. A local file-change notification lets another launch request Settings. No input command is accepted through this file. Losing overlay focus cancels selection and attempts to release any held mouse button.

- **Windows** uses Qt cursor positioning and SendInput for mouse actions. Keep the app at normal user privilege. Elevated or protected windows may reject events.
- **macOS** posts Quartz mouse events. Review the Accessibility grant carefully. It can allow much broader control than the app uses. Disabling control in the app does not remove the OS grant. Quit and remove the grant in System Settings under Privacy & Security → Accessibility to revoke it.
- **Verification** · The local candidate archives have no verified publisher identity. Keep OS protections enabled. Run only builds from a trusted source. See the [native checklist](docs/RELEASE.md).

## Linux permissions and interfaces

- **KDE Wayland.** The application requests the pointer device through the [RemoteDesktop portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.RemoteDesktop.html). The application rejects a response that includes other device types, screen streams or clipboard access. It sends pointer, button and scroll events through libei. It checks the lock state before connecting and tears down the session on a KDE lock signal. A grant can be restored after unlock if KDE and the user allowed it.
- **niri.** This backend uses the [Wayland virtual pointer protocol](https://gitlab.freedesktop.org/wlroots/wlr-protocols/-/blob/master/unstable/wlr-virtual-pointer-unstable-v1.xml). The app requires explicit enablement each run. That switch is enforced by the application. The compositor can expose the protocol without a permission dialog. The app does not use the KDE token or assume the KDE lock service is available on niri. Only one supported display is accepted. The overlay must have focus for actions, and it cancels on focus loss.
- **Keyboard.** KDE global shortcuts and modifier state activate modes. The overlay receives keyboard events while focused. A Wayland keyboard listener uses the keymap and modifier state and discards individual key events. No raw input devices, input-group membership, root service, keyboard emulation or uinput device are used by the application. Shortcut setup is distinct from pointer permission.
- **Hints.** On demand, the KWin helper reports window IDs, PIDs, screen geometry, desktop, activity and stacking information. Its contents are checked against the build digest before loading. AT-SPI provides roles, states, geometry, toolkit identifiers, parent references and hit tests. The scanner does not request document text, passwords or screenshots. It bounds the traversal and rechecks the target before a click. There can still be a race if a window changes immediately after validation. A grid point is geometric and carries no identity check.
- **Local communication.** The session bus exposes commands to show Settings, toggle modes, open previews, report status and quit. It does not expose a call to click an arbitrary coordinate, send keys or approve a grant. Other processes with access to the same user's session bus can invoke these commands. The app makes no network requests and has no analytics, account, cloud service or automatic updater. This is a native desktop app, not a security sandbox.

## Local state

With the default Linux configuration locations, the app can use the following files.

| Location relative to the home directory | Purpose |
| --- | --- |
| `.config/local.nima/personal-pointer.conf` | Language, layout, speed, shortcuts and pause state |
| `.config/local.nima/personal-pointer/profile.json` | Optional physical key calibration |
| `.config/local.nima/personal-pointer/pointer-permission` | Optional KDE restoration token. Keep it private |
| `.config/autostart/local.nima.PersonalPointer.desktop` | Optional KDE startup entry |
| `.config/xkb/` and `.config/kxkbrc` | Only the optional per-user ISO mapping helper changes these |
| `.local/state/personal-pointer/` | Backups of replaced bundle files made by the upgrade command |

KDE can also keep shortcut entries and portal permissions in its own stores. A remembered token is restricted to its owner and is never printed by `--status`. File permissions do not protect data from another compromised program running as the same user. The program does not store typed text, screenshots, hint lists or an input history.

**Pause** stops live control while preserving a remembered grant. **Revoke access** ends the current pointer session, removes the local token and requests deletion of the corresponding portal permission. Check the status message. If KDE does not confirm deletion, inspect its portal permissions before assuming the desktop record has gone. Removing the binary alone does not revoke an existing grant.

## Reporting a problem

For sensitive issues, use GitHub private vulnerability reporting if enabled. Otherwise open a minimal issue asking for a private contact channel. Keep credentials, tokens, private screen contents and detailed exploit instructions out of public issues. Include the app version, desktop, scale and a minimal description using synthetic data.
