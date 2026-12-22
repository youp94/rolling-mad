"""Detect large relative slowdowns on the bundled held-out SQLite trace."""
import argparse
import csv
import math
from pathlib import Path
from statistics import median

WIDTHS = (1023, 8191, 16383)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path)
    parser.add_argument("--max-ratio", type=float, default=1.25,
                        help="Maximum median optimized/best-baseline time ratio.")
    args = parser.parse_args()
    if not math.isfinite(args.max_ratio) or args.max_ratio <= 0:
        parser.error("--max-ratio must be finite and positive")
    ratios = {}
    with args.results.open(newline="", encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            width = int(row["window"])
            if Path(row["file"]).name != "sqlite_bursts.i16" or width not in WIDTHS:
                continue
            times = [float(row[key]) for key in ("sorted_ms", "tree_ms", "optimized_ms")]
            if width in ratios or any(not math.isfinite(t) or t <= 0 for t in times):
                parser.error("duplicate width or invalid timing")
            if int(row["samples"]) != 100000 or int(row["outputs"]) != 100001 - width:
                parser.error("unexpected held-out sample or output count")
            ratios[width] = times[2] / min(times[:2])
    if set(ratios) != set(WIDTHS):
        parser.error("missing held-out benchmark widths")
    ratio = median(ratios.values())
    print(f"Median optimized/best-baseline ratio: {ratio:.3f} (limit {args.max_ratio:.2f})")
    if ratio > args.max_ratio:
        parser.exit(1, "Large relative performance regression detected. Re-run on a quiet host.\n")


if __name__ == "__main__":
    main()
