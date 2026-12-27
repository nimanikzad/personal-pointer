#!/usr/bin/env python3
"""Install a staged Personal Pointer bundle under ~/.local or remove matching files."""

import argparse
import filecmp
import os
from pathlib import Path
import shutil
import tempfile


APP = "local.nima.PersonalPointer"
FILES = [
    f"share/applications/{APP}.desktop",
    *[f"share/icons/hicolor/{n}x{n}/apps/{APP}.png" for n in (16, 24, 32, 48, 64, 128, 256, 512)],
    *[f"share/personal-pointer/{name}" for name in (
        "autostart.desktop", "window-snapshot.js", "chapehzad.py", "niri.kdl",
        "xkb/rules/evdev.post", "xkb/symbols/personal_pointer",
    )],
    "bin/personal-pointer",
]


def replace(source, target):
    target.parent.mkdir(mode=0o755, parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as tmp:
        try:
            with source.open("rb") as f:
                shutil.copyfileobj(f, tmp)
            tmp.flush()
            os.fchmod(tmp.fileno(), source.stat().st_mode & 0o755)
            os.replace(tmp.name, target)
        finally:
            Path(tmp.name).unlink(missing_ok=True)


def apply(action):
    bundle = Path(__file__).resolve().parent
    prefix = Path.home() / ".local"
    if bundle == prefix.resolve():
        raise ValueError("Run the installer from the extracted archive.")
    changes = []
    for name in FILES:
        source, target = bundle / name, prefix / name
        if source.is_symlink() or not source.is_file() or not source.resolve().is_relative_to(bundle):
            raise ValueError(f"Missing or unsafe package file: {name}")
        if (not target.resolve().is_relative_to(prefix.resolve()) or target.is_symlink()
                or (target.exists() and (not target.is_file() or target.stat().st_uid != os.geteuid()))):
            raise ValueError(f"Refusing to change {target}")
        exists = target.exists()
        same = exists and filecmp.cmp(source, target, shallow=False)
        if action == "uninstall":
            if same:
                changes.append((source, target))
            elif exists:
                print(f"Kept modified file: {target}")
        elif not same:
            if exists and action != "upgrade":
                raise ValueError(f"Existing file: {target}. Use upgrade to back up and replace the old version.")
            changes.append((source, target))

    backup = None
    if action == "upgrade" and changes:
        state = Path.home() / ".local/state/personal-pointer"
        state.mkdir(mode=0o700, parents=True, exist_ok=True)
        backup = Path(tempfile.mkdtemp(prefix="backup-", dir=state))
        for _, target in changes:
            if target.exists():
                replace(target, backup / target.relative_to(prefix))
        print(f"Backup: {backup}")

    completed = []
    try:
        for source, target in changes:
            if action == "uninstall":
                target.unlink()
            else:
                replace(source, target)
            completed.append((source, target))
    except OSError:
        for source, target in reversed(completed):
            if action == "uninstall":
                replace(source, target)
            elif backup and (old := backup / target.relative_to(prefix)).is_file():
                replace(old, target)
            else:
                target.unlink(missing_ok=True)
        raise
    print(f"{action}: {len(changes)} file(s) changed. Preferences and keyboard settings were left alone.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["install", "upgrade", "uninstall"])
    args = parser.parse_args()
    if os.geteuid() == 0:
        parser.error("Run this as your desktop user, without sudo.")
    try:
        apply(args.action)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
