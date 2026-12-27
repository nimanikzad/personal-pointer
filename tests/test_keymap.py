#!/usr/bin/env python3
"""Exercise XKB opt-in and rollback entirely within a synthetic profile."""

import importlib.util
import os
from pathlib import Path
import subprocess
import tempfile
from unittest.mock import patch


script = Path(__file__).resolve().parents[1] / "packaging/chapehzad.py"
spec = importlib.util.spec_from_file_location("keymap", script)
keymap = importlib.util.module_from_spec(spec)
spec.loader.exec_module(keymap)


def run():
    with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, {"XDG_CONFIG_HOME": tmp}):
        config = {"Options": "grp:alt_shift_toggle", "Use": "true", "ResetOldOptions": "true",
                  "LayoutList": "us,ir", "VariantList": ",winkeys"}
        keymap.read_option = config.__getitem__
        keymap.write_options = lambda values: config.update(Options=",".join(values))
        rules = Path(tmp) / "xkb/rules/evdev.post"
        symbols = Path(tmp) / "xkb/symbols/personal_pointer"
        rules.parent.mkdir(parents=True)
        rules.write_bytes(b"// local layout\n")
        original = rules.read_bytes()
        for live in (False, True):
            keymap.configure(True, live)
            keymap.configure(True, live)
            assert config["Options"].count(keymap.OPTION) == 1
            assert (keymap.LIVE_OPTION in config["Options"]) == live
            assert rules.read_bytes().count(keymap.BEGIN) == 1
            assert b"F24" in symbols.read_bytes()
            keymap.configure(False, False)
            assert not symbols.exists() and rules.read_bytes() == original
            assert config["Options"] == "grp:alt_shift_toggle"
        with patch.object(keymap, "write_options", side_effect=subprocess.CalledProcessError(1, "test")):
            try:
                keymap.configure(True, True)
            except subprocess.CalledProcessError:
                pass
            else:
                raise AssertionError("Write failure was not propagated")
        assert not symbols.exists() and rules.read_bytes() == original
        symbols.write_bytes(b"unrelated")
        try:
            keymap.configure(True, False)
        except ValueError:
            pass
        else:
            raise AssertionError("Custom keymap was accepted")
        assert symbols.read_bytes() == b"unrelated"
        print("XKB passed: opt-in, compose fallback, repeat, rollback and conflict")


if __name__ == "__main__":
    run()
