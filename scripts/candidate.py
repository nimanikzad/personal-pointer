"""Check release names, payload identities and archive safety. No network calls."""
import plistlib
import re
import stat
import struct
import sys
import tarfile
import zipfile
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parents[1]
cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
base = re.search(r"project\(PersonalPointer VERSION (\d+\.\d+\.\d+) ", cmake)[1]
version = re.search(r'set\(PP_RELEASE_VERSION "([^"]+)"\)', cmake)[1].replace("${PROJECT_VERSION}", base)
if not re.fullmatch(r"\d+\.\d+\.\d+(-rc\d+)?", version):
    raise ValueError("Invalid release version")


def require(value, message):
    if not value:
        raise ValueError(message)


def safe(name):
    path = PurePosixPath(name)
    require(name and not path.is_absolute() and ".." not in path.parts and "\\" not in name
            and ":" not in name and not any(part in (".git", ".env", ".ssh", ".aws", ".codex") for part in path.parts),
            f"Unsafe archive entry: {name!r}")


def universal(image):
    magic, count = struct.unpack_from(">II", image)
    require(magic in (0xcafebabe, 0xcafebabf) and count == 2, "Expected two universal Mach-O slices")
    layout = ">IIIII" if magic == 0xcafebabe else ">IIQQII"
    cpus = set()
    for i in range(count):
        cpu, _, offset, size, *_ = struct.unpack_from(layout, image, 8 + i * struct.calcsize(layout))
        require(size >= 32 and offset + size <= len(image), "Truncated Mach-O slice")
        require(struct.unpack_from("<II", image, offset) == (0xfeedfacf, cpu), "Wrong Mach-O slice")
        cpus.add(cpu)
    require(cpus == {0x01000007, 0x0100000c}, "Expected Intel and Apple Silicon")


def windows_x64(image):
    require(image[:2] == b"MZ" and len(image) >= 64, "Expected a Windows image")
    offset, = struct.unpack_from("<I", image, 60)
    require(image[offset:offset+6] == b"PE\0\0\x64\x86", "Expected a Windows x64 image")


def inspect(path, mac):
    with zipfile.ZipFile(path) as z:
        require(z.testzip() is None, "Corrupt candidate")
        names = set(z.namelist())
        require(len(names) == len(z.infolist()), "Duplicate archive member")
        for entry in z.infolist():
            safe(entry.filename)
            if stat.S_ISLNK(entry.external_attr >> 16):
                require(mac, "Unexpected Windows link")
                safe(z.read(entry).decode())
        if mac:
            prefix = "Personal Pointer.app/Contents/"
            plist = plistlib.loads(z.read(prefix + "Info.plist"))
            require(plist["CFBundleIdentifier"] == "com.nimanikzad.personalpointer", "Wrong app identifier")
            require(plist["CFBundleShortVersionString"] == base, "Wrong app version")
            require(plist["CFBundleExecutable"] == "Personal Pointer", "Wrong executable name")
            exe = prefix + "MacOS/Personal Pointer"
            require(z.getinfo(exe).external_attr >> 16 & 0o111, "Missing executable permission")
            universal(z.read(exe))
            require(prefix + "PlugIns/platforms/libqcocoa.dylib" in names, "Missing cocoa plugin")
            require(prefix + "_CodeSignature/CodeResources" in names, "Missing app signature manifest")
        else:
            prefix = "Personal Pointer/"
            windows_x64(z.read(prefix + "personal-pointer.exe"))
            for dll in ("Qt6Core.dll", "Qt6Gui.dll", "Qt6Widgets.dll", "platforms/qwindows.dll"):
                require(prefix + dll in names, f"Missing runtime: {dll}")
                windows_x64(z.read(prefix + dll))
        print("Verified", path.name)


def check(directory):
    prefix = "personal-pointer-" + version
    expected = {prefix + name for name in ("-windows-x64.zip", "-macos-universal.zip", "-source.tar.gz")}
    require({p.name for p in directory.iterdir() if p.name.endswith((".zip", ".tar.gz"))} == expected,
            "Expected exactly the matching three archives")
    for target in ("windows-x64", "macos-universal"):
        inspect(directory / f"{prefix}-{target}.zip", target.startswith("macos"))
    with tarfile.open(directory / (prefix + "-source.tar.gz")) as source:
        seen = set()
        for entry in source:
            safe(entry.name)
            require(entry.name == prefix or entry.name.startswith(prefix + "/"), "Wrong source prefix")
            require(entry.name not in seen, "Duplicate source entry")
            seen.add(entry.name)
            require(entry.isdir() or entry.isfile(), "Unexpected link in source")
        require(prefix + "/CMakeLists.txt" in source.getnames(), "Source missing CMake project")
        require(source.extractfile(prefix + "/CMakeLists.txt").read() == cmake.encode(), "Stale source version")
        for required in ("app/native/Windows.cpp", "app/native/Mac.mm", "scripts/candidate.py",
                         "docs/NATIVE.fa.md", ".github/workflows/native.yml"):
            require(prefix + "/" + required in seen, f"Missing source file: {required}")
        print("Verified matching source")


if __name__ == "__main__":
    if sys.argv[1:] == ["version"]:
        print(version)
    elif len(sys.argv) == 3 and sys.argv[1] == "verify":
        check(Path(sys.argv[2]))
    else:
        raise SystemExit("Usage: candidate.py version | verify DIRECTORY")
