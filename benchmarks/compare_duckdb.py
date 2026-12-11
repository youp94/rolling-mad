"""Optional DuckDB comparison. Checks all emitted rows against the native CLI."""
import argparse
import csv
import statistics
import struct
import subprocess
import sys
import time
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="raw signed little-endian int16 samples")
    parser.add_argument("--cli", type=Path, default=Path("./mad_cli"))
    parser.add_argument("--widths", nargs="+", type=int, default=[63, 1023, 8191, 16383])
    args = parser.parse_args()
    if any(w < 1 or w % 2 == 0 for w in args.widths):
        parser.error("each width must be positive and odd")
    try:
        import duckdb
    except ImportError:
        parser.exit(2, "Install the duckdb Python package to run this optional comparison.\n")

    values = [v for v, in struct.iter_unpack("<h", args.input.read_bytes())]
    lines = "".join(f"{v}\n" for v in values)
    db = duckdb.connect()
    db.execute("SET threads = 1")
    db.execute("CREATE TABLE input_data (id INTEGER, value SMALLINT)")
    db.executemany("INSERT INTO input_data VALUES (?, ?)", list(enumerate(values)))
    out = csv.writer(sys.stdout)
    out.writerow(["duckdb_version", "window", "checked_outputs", "sql_median_ms"])
    for w in args.widths:
        if w > len(values):
            continue
        # Widen for intermediate signed differences near the ends of the int16 domain.
        inner = f"""SELECT id, mad(CAST(value AS INTEGER)) OVER (
            ORDER BY id ROWS BETWEEN {w-1} PRECEDING AND CURRENT ROW
        ) AS d FROM input_data"""
        valid = f"FROM ({inner}) q WHERE id >= {w-1}"
        result = db.execute("SELECT d " + valid + " ORDER BY id").fetchall()
        native = subprocess.run([str(args.cli.resolve()), str(w)], input=lines,
                                capture_output=True, text=True, check=True)
        expected = [int(s) for s in native.stdout.splitlines()]
        if [r[0] for r in result] != expected:
            raise RuntimeError(f"DuckDB/native mismatch at width {w}")
        times = []
        for rep in range(10):
            start = time.perf_counter_ns()
            checksum, = db.execute("SELECT SUM(d) " + valid).fetchone()
            dt = (time.perf_counter_ns() - start) / 1e6
            if checksum != sum(expected):
                raise RuntimeError("timed query checksum differs")
            if rep:
                times.append(dt)
        out.writerow([duckdb.__version__, w, len(expected), statistics.median(times)])
    db.close()


if __name__ == "__main__":
    main()
