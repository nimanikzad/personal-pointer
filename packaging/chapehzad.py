#!/usr/bin/env python3
"""Enable or remove Personal Pointer's KDE keyboard option for the current user."""

import argparse
import os
from pathlib import Path
import stat
import subprocess
import tempfile


OPTION = "personal_pointer:chapehzad"
LIVE_OPTION = "compose:102"
BEGIN = b"// BEGIN Personal Pointer\n"
END = b"// END Personal Pointer\n"


def read_option(key: str) -> str:
    return subprocess.check_output(
        ["kreadconfig6", "--file", "kxkbrc", "--group", "Layout", "--key", key],
        text=True,
    ).strip()


def write_options(options: list[str]) -> None:
    subprocess.run(
        ["kwriteconfig6", "--file", "kxkbrc", "--group", "Layout",
         "--key", "Options", "--notify", ",".join(options)],
        check=True,
    )


def original(path: Path) -> bytes | None:
    if path.is_symlink() or (path.exists() and not path.is_file()):
        raise ValueError(f"Unsupported configuration path: {path}")
    return path.read_bytes() if path.exists() else None


def save(path: Path, value: bytes | None) -> None:
    if value is None:
        path.unlink(missing_ok=True)
        return
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    mode = stat.S_IMODE(path.stat().st_mode) if path.exists() else 0o600
    fd, staging = tempfile.mkstemp(prefix="." + path.name + ".", dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as stream:
            os.fchmod(stream.fileno(), mode)
            stream.write(value)
        os.replace(staging, path)
    finally:
        Path(staging).unlink(missing_ok=True)


def configure(enable: bool, live: bool) -> None:
    config = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")
    data = Path(__file__).resolve().parent / "xkb"
    symbols = config / "xkb" / "symbols" / "personal_pointer"
    rules = config / "xkb" / "rules" / "evdev.post"
    live_marker = config / "xkb" / ".personal-pointer-live-compose"
    live_marker_value = (LIVE_OPTION + "\n").encode()
    old_symbols, old_rules = original(symbols), original(rules)
    old_marker = original(live_marker)
    replacement = (data / "symbols" / "personal_pointer").read_bytes()
    section = BEGIN + (data / "rules" / "evdev.post").read_bytes() + END
    existing = old_rules or b""
    options = [opt for opt in read_option("Options").split(",") if opt]
    if old_symbols not in (None, replacement):
        raise ValueError(f"Custom symbols already exist at {symbols}")
    if OPTION.encode() in existing.replace(section, b"") or existing.count(section) > 1:
        raise ValueError(f"Conflicting keyboard rule in {rules}")
    if old_marker not in (None, live_marker_value):
        raise ValueError(f"Unrecognized fallback marker at {live_marker}")

    if enable:
        if read_option("Use").lower() != "true" or read_option("ResetOldOptions").lower() != "true":
            raise ValueError("Enable KDE keyboard layouts and custom options first.")
        new_rules = existing if section in existing else existing + (
            b"\n" if existing and not existing.endswith(b"\n") else b""
        ) + section
        new_options = options.copy()
        if OPTION not in options:
            new_options.append(OPTION)
        add_live_option = live and LIVE_OPTION not in options
        if live:
            if read_option("LayoutList") != "us,ir" or read_option("VariantList") != ",winkeys":
                raise ValueError("The live fallback is only supported for English (US), Persian (Windows).")
            if any(option.startswith("compose:") and option != LIVE_OPTION for option in options):
                raise ValueError("The live fallback would conflict with an existing Compose setting.")
        if add_live_option:
            new_options.insert(new_options.index(OPTION), LIVE_OPTION)
        try:
            if old_symbols != replacement:
                save(symbols, replacement)
            if old_rules != new_rules:
                save(rules, new_rules)
            if add_live_option:
                save(live_marker, live_marker_value)
            if new_options != options:
                write_options(new_options)
        except (OSError, subprocess.CalledProcessError):
            save(symbols, old_symbols)
            save(rules, old_rules)
            save(live_marker, old_marker)
            raise
    else:
        remove = {OPTION, LIVE_OPTION} if old_marker else {OPTION}
        new_options = [option for option in options if option not in remove]
        if new_options != options:
            write_options(new_options)
        if old_marker:
            save(live_marker, None)
        if section in existing:
            save(rules, existing.replace(section, b"", 1) or None)
        if old_symbols == replacement:
            save(symbols, None)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("enable", "disable"))
    parser.add_argument("--live-first-layout", action="store_true", help="Also reserve the key in English before the next KDE login.")
    arguments = parser.parse_args()
    if arguments.action != "enable" and arguments.live_first_layout:
        parser.error("--live-first-layout requires enable")
    try:
        configure(arguments.action == "enable", arguments.live_first_layout)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")
