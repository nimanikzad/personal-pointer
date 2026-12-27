#!/usr/bin/env python3
"""Test the packaged installer against a disposable home, never the caller's home."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def test_install(bundle):
    with tempfile.TemporaryDirectory() as directory:
        temp = Path(directory)
        home = temp / "home"
        home.mkdir()
        installer = temp / "package/install.py"
        shutil.copytree(bundle, installer.parent)
        shutil.copyfile(Path(__file__).resolve().parents[1] / "packaging/user_install.py", installer)
        def run(action, expected=0):
            finished = subprocess.run([sys.executable, installer, action], cwd=home, env={"HOME": str(home)},
                                      capture_output=True, text=True, timeout=15)
            assert finished.returncode == expected, finished.stderr

        exe = home / ".local/bin/personal-pointer"
        desktop = home / ".local/share/applications/local.nima.PersonalPointer.desktop"
        run("install")
        assert os.access(exe, os.X_OK) and desktop.is_file()
        run("install")
        exe.write_bytes(b"previous")
        run("install", 1)
        assert exe.read_bytes() == b"previous"
        run("upgrade")
        backup = list(home.glob(".local/state/personal-pointer/backup-*/bin/personal-pointer"))
        assert len(backup) == 1 and backup[0].read_bytes() == b"previous"
        desktop.write_text("custom")
        run("uninstall")
        assert not exe.exists() and desktop.read_text() == "custom"
        desktop.unlink()
        exe.symlink_to(home / "unrelated")
        run("install", 1)
        assert not desktop.exists() and not (home / "unrelated").exists()
        print("Installer passed: clean, repeat, conflict, upgrade, backup, removal, symlink")


if __name__ == "__main__":
    if os.geteuid() == 0:
        # Stage a readable copy before dropping privileges inside a CI container.
        import pwd
        user = pwd.getpwnam("nobody")
        with tempfile.TemporaryDirectory() as path:
            root = Path(path)
            root.chmod(0o755)
            shutil.copytree(Path(sys.argv[1]).resolve(), root / "bundle")
            for name in ("packaging/user_install.py", "tests/test_install.py"):
                (root / name).parent.mkdir(exist_ok=True)
                shutil.copyfile(Path(__file__).resolve().parents[1] / name, root / name)
            subprocess.run([sys.executable, root / "tests/test_install.py", root / "bundle"],
                           user=user.pw_uid, group=user.pw_gid, extra_groups=[], cwd=root, check=True)
    else:
        test_install(Path(sys.argv[1]).resolve())
