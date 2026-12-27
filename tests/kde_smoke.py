#!/usr/bin/env python3
"""Measure native grid exposure/focus cycles without requesting pointer access."""
import argparse
import math
import re
import subprocess
import time
from pathlib import Path


def call(method):
    return subprocess.run(
        ["busctl", "--user", "call", "local.nima.PersonalPointer", "/PersonalPointer",
         "local.nima.PersonalPointer", method], capture_output=True, text=True, timeout=2,
        check=True,
    ).stdout


def wait_state(pattern, process):
    deadline = time.monotonic() + 2
    while time.monotonic() < deadline and process.poll() is None:
        try:
            state = call("State")
        except subprocess.CalledProcessError:
            state = ""
        if re.search(pattern, state):
            return state
        time.sleep(0.006)
    raise RuntimeError(f"State not reached: {pattern}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("--cycles", type=int, default=50)
    parser.add_argument("--log", type=Path, default=Path("kde-smoke.log"))
    args = parser.parse_args()
    with args.log.open("w") as log, subprocess.Popen(
        [args.binary.resolve(), "--no-shortcuts", "--preview"], stderr=log, stdout=log,
    ) as process:
        try:
            wait_state(r"mode=grid pointer=closed preview=yes frames=1 depth=0 focused=1", process)
            call("Preview")
            wait_state(r"mode=idle pointer=closed .*focused=0", process)
            timings = []
            for count in range(2, args.cycles + 2):
                started = time.monotonic()
                call("Preview")
                wait_state(rf"mode=grid pointer=closed preview=yes frames={count} depth=0 focused=1", process)
                timings.append((time.monotonic() - started) * 1000)
                call("Preview")
                wait_state(r"mode=idle pointer=closed .*focused=0", process)
            # Linux PSS shares the cost of mapped libraries across processes.
            rollup = Path(f"/proc/{process.pid}/smaps_rollup")
            if rollup.is_file():
                memory = dict(re.findall(r"^(Rss|Pss|Private_Dirty):\s+(\d+)", rollup.read_text(), re.M))
                print("After closing grid | " + " | ".join(f"{name} {int(kb) / 1024:.1f} MiB" for name, kb in memory.items()))
            call("Quit")
            assert process.wait(timeout=5) == 0
            p95 = sorted(timings)[math.ceil(len(timings) * 0.95) - 1]
            print(f"{args.cycles} cycles passed | activation-to-frame-and-focus p95 {p95:.1f} ms")
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()


if __name__ == "__main__":
    main()
