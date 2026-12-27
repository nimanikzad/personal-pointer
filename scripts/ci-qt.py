"""Install a pinned, relocatable Qt Base SDK into the GitHub runner's temp directory."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys

# Use the vendor's per-compiler layout. In Qt 6.11 the Windows MSVC and MinGW
# indexes no longer share the same Updates.xml. Both archives contain Qt Test.
KITS = {
    "win32": (
        "windows_x86/desktop/qt6_6113/qt6_6113_msvc2022_64/qt.qt6.6113.win64_msvc2022_64",
        "6.11.3-0-202610220312qtbase-Windows-Windows_11_24H2-MSVC2022-Windows-Windows_11_24H2-X86_64.7z",
        "68be61b613b963daf206834fdcc57dd3b84baff3082e50679e5846ca4a7a8b86",
        "windeployqt.exe",
    ),
    "darwin": (
        "mac_x64/desktop/qt6_6113/qt6_6113/qt.qt6.6113.clang_64",
        "6.11.3-0-202610220312qtbase-MacOS-MacOS_15-Clang-MacOS-MacOS_15-X86_64-ARM64.7z",
        "fb9e4a68f2d217dcea330208a79b087b3f729cc7118ff2ca40be193cf80c7606",
        "macdeployqt",
    ),
}


def extract(platform, archive, root):
    _, _, expected, deploy = KITS[platform]
    with archive.open("rb") as stream:
        hasher = hashlib.sha256()
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            hasher.update(chunk)
        digest = hasher.hexdigest()
    if digest != expected:
        raise ValueError("The downloaded Qt SDK does not match the pinned SHA-256")
    sevenzip = shutil.which("7zz") or shutil.which("7z")
    if not sevenzip:
        raise RuntimeError("7-Zip is required on the build runner")
    root.mkdir()
    subprocess.run([sevenzip, "x", str(archive), "-o" + str(root), "-y"], check=True)
    for relative in ("lib/cmake/Qt6/Qt6Config.cmake", "bin/" + deploy):
        if not (root / relative).is_file():
            raise RuntimeError(f"Missing Qt SDK file: {relative}")
    (root / "bin/qt.conf").write_text("[Paths]\nPrefix=..\n", encoding="ascii")
    print(f"Verified {platform} desktop Qt 6.11.3, SHA-256 {digest}")


def main():
    temp = Path(os.environ["RUNNER_TEMP"])
    root = temp / "qt-6.11.3"
    folder, filename, _, _ = KITS[sys.platform]
    archive = temp / filename
    url = f"https://download.qt.io/online/qtsdkrepository/{folder}/{filename}"
    subprocess.run(["curl", "--proto", "=https", "--proto-redir", "=https", "-fsSL",
                    "--max-time", "180", "--retry", "3", "--output", str(archive), url], check=True)
    extract(sys.platform, archive, root)
    for env, value in (("GITHUB_ENV", f"QT_ROOT_DIR={root}"), ("GITHUB_PATH", str(root / "bin"))):
        with Path(os.environ[env]).open("a", encoding="utf-8") as stream:
            print(value, file=stream)


if __name__ == "__main__":
    main()
