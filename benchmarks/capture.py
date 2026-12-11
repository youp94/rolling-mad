"""Collect local timestamped SQLite query latencies. No network or external database."""
import argparse
import csv
import gzip
import random
import sqlite3
import time
from pathlib import Path


def capture(path, count, held_out=False):
    rng = random.Random(11939 if held_out else 881)
    db = sqlite3.connect(":memory:")
    db.execute("CREATE TABLE events (id INTEGER PRIMARY KEY, amount INTEGER NOT NULL)")
    rows = 65536
    db.executemany("INSERT INTO events VALUES (?, ?)", ((i, rng.randrange(2000)) for i in range(rows)))
    sql = ("SELECT amount FROM events WHERE id = ?",
           "SELECT sum(amount) FROM events WHERE id BETWEEN ? AND ?")
    with gzip.open(path, "wt", newline="") as f:
        out = csv.writer(f)
        out.writerow(("elapsed_ns", "latency_ns"))
        origin = time.perf_counter_ns()
        for i in range(count):
            key = rng.randrange(rows - 1024)
            is_range = rng.randrange(10) < (7 if (i // 8192) % 2 else 2)
            span = 255
            if held_out:
                is_range = rng.randrange(100) < (10, 85, 35, 60)[(i // 3200) % 4]
                span = rng.choice((31, 63, 127, 511, 1023))
            args = (key, key + span) if is_range else (key,)
            begin = time.perf_counter_ns()
            db.execute(sql[is_range], args).fetchone()
            end = time.perf_counter_ns()
            out.writerow((end - origin, end - begin))
    db.close()


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    p.add_argument("--count", type=int, default=100000)
    p.add_argument("--held-out", action="store_true")
    args = p.parse_args()
    capture(args.out, args.count, args.held_out)
