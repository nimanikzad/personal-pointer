# Changes

## 2.4.0-rc1

- Added Windows x64 and macOS universal test builds with desktop hotkeys, tray or menu bar control, and opt-in pointer access.
- Shared the three grid layouts, physical-key translation, movement and practice UI in Persian and English. On Windows and Mac, Shift + Space sends a double-click in free movement, even if the destination takes focus on the first click.
- Fixed a macOS overlay focus issue so typing reaches the grid while mouse events pass through to the target.
- Added isolated input tests, a deployed executable self-test, package inspection and an artifact-only CI workflow. See [release checks](docs/RELEASE.md) for outstanding native verification.

## 2.3.0

- Click at the current pointer position with either Enter key during free movement. Shift + Enter right-clicks. Two fast taps produce two normal clicks for native double-click handling.
- Keep free movement active across clicks, ignore keyboard auto-repeat, and protect drags and modified shortcuts.
- Added a selectable ISO shortcut example for niri alongside the standard one. A fast Ctrl + ISO chord toggles once even if the overlay sees Ctrl release before the command arrives.
- Opening free movement on niri without permission now focuses the explicit enable button. Space confirms for the current run.
- Extended the bilingual key guide and the isolated niri and KDE tests.

## 2.2.0

- The selected layout now applies to keyboard shortcuts, the tray, the launcher, the command line, both practice views and the live overlay. The settings preview updates with each layout.
- In six bands, typing the third key moves the pointer immediately without clicking. Enter confirms the current position, Shift + Enter right-clicks and Esc leaves the pointer in place.
- Replaced the 34-key refinement map with nine points. Use UIO, JKL and M comma period, or digits on the number row and keypad, including with Num Lock off. Choose automatic or manual confirmation.
- Practice uses the live selection models, accepts new targets, keeps the map fixed between steps and highlights the active band, row and point. Practice sends no pointer actions.
- Added regression coverage for every address, boundary cells, preview routes, changes of layout, keyboard focus, and click delivery on isolated niri and KWin desktops.

## 2.1.0

- Restructured Settings around pointer control, appearance, movement and a searchable shortcut guide. The sidebar adapts to narrow windows and supports English and Persian.
- Added clickable practice keys and a confined movement exercise using the same physical key positions and speed logic as live control.
- Added system, light and dark themes, five accent colors and a live six-band font size and label opacity preview.
- Added independent precision speed and optional double-tap boost. Resetting one group preserves unrelated settings.
- Added keyboard navigation, accessible control names, and regression tests for layout, focus loss, persistence and movement.
- Existing users keep their chosen grid. The exercises require no pointer grant. niri still requires explicit activation for live control on each launch.

## 2.0.0

- English and Persian controls, complete with a guided, click-free exercise and a keyboard reference.
- Native dark and light themes, legible grid labels and a nearby enlargement for the final point.
- Adjustable constant speed, separate Ctrl and Shift shortcut switches and a persistent Pause setting.
- Grid access from the tray and launcher, a keyboard fallback when no ISO mapping is detected, and an optional KDE sign-in switch.
- Experimental one-display niri support for the grid, movement, buttons, drag and scroll.
- Stricter portal response checks, clearer revocation feedback and a digest check for the KWin helper.
- Numbered hints keep press order during overlapping key releases. A click still requires revalidation.
- Private desktop tests for mixed keyboard layouts, Firefox, GTK, Qt and niri, plus a user installer with upgrade backups.

### Upgrading from the local 1.9 series

Quit the previous instance first. Existing grid preferences keep the original Persian interface until you switch languages. Restore grants remain KDE-specific. The niri backend starts with live control disabled.
