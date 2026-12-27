"""Wrap the project's existing PNG artwork in native icon containers."""
from pathlib import Path
import struct

base = Path(__file__).resolve().parents[1] / "packaging/icons"
images = {}
for size in (16, 24, 32, 48, 64, 128, 256, 512):
    png = (base / f"{size}.png").read_bytes()
    assert png[:8] == b"\x89PNG\r\n\x1a\n" and struct.unpack(">II", png[16:24]) == (size, size)
    images[size] = png
sizes = [s for s in images if s < 512]
ico = struct.pack("<HHH", 0, 1, len(sizes))
payload = b""
for size in sizes:
    png = images[size]
    ico += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(png),
                       6 + 16 * len(sizes) + len(payload))
    payload += png
(base / "pointer.ico").write_bytes(ico + payload)
payload = b""
for tag, size in [(b"icp4",16), (b"icp5",32), (b"icp6",64), (b"ic07",128),
                  (b"ic08",256), (b"ic09",512), (b"ic11",32), (b"ic12",64),
                  (b"ic13",256), (b"ic14",512)]:
    payload += struct.pack(">4sI", tag, 8 + len(images[size])) + images[size]
(base / "pointer.icns").write_bytes(struct.pack(">4sI", b"icns", 8 + len(payload)) + payload)
