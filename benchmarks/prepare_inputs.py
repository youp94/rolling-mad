"""Reconstruct benchmark inputs from the saved SQLite traces and fixed seeds."""
import argparse
import csv
import gzip
import random
import shutil
import struct
import subprocess
from pathlib import Path

DATA = Path(__file__).resolve().parent / "data"


def prepare(out):
    out.mkdir(exist_ok=True, parents=True)
    for label in ("sqlite_latency", "sqlite_bursts"):
        with gzip.open(DATA / (label + ".csv.gz"), "rt") as f:
            ticks = [int(row["latency_ns"]) // 100 for row in csv.DictReader(f)]
        # Fail explicitly if a new trace is outside the supported sample domain.
        (out / (label + ".i16")).write_bytes(struct.pack(f"<{len(ticks)}h", *ticks))
    (out / "uniform.i16").write_bytes(random.Random(4619812).randbytes(200000))
    rng = random.Random(73019)
    values = []
    for i in range(100000):
        phase = (i // 6000) % 4
        if phase == 0:
            v = rng.randrange(12)
        elif phase == 1:
            v = rng.randrange(-32768, 32768)
        elif phase == 2:
            v = -32768 if i % 2 == 0 else 32767
        else:
            v = (i * 37) % 65536 - 32768
        values.append(v)
    (out / "regime_shifts.i16").write_bytes(struct.pack(f"<{len(values)}h", *values))
    for name in ("audio-channel-front-left", "camera-shutter"):
        src = Path("/usr/share/sounds/freedesktop/stereo") / (name + ".oga")
        if src.exists() and shutil.which("ffmpeg"):
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(src), "-ac", "1",
                            "-ar", "16000", "-f", "s16le", str(out / (name + ".i16"))], check=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("directory", type=Path)
    prepare(p.parse_args().directory)
