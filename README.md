# Exact rolling median absolute deviation

A C++17 implementation and Python package for calculating exact rolling MAD on numeric streams. The original optimized kernel targets signed 16-bit observations. It emits the unscaled median absolute deviation for each complete trailing window of fixed odd width. An input of N samples produces max(0, N − W + 1) outputs. Duplicate readings and negative values retain their usual statistical meaning. Windows are measured in samples. For timestamped telemetry, feed samples in time order.

[Read the first-draft technical note (PDF)](https://github.com/youp94/rolling-mad/blob/main/rolling-mad-draft.pdf)

## Python package

The distribution is named `rolling-mad` and the Python module is `rolling_mad`.
To build from a source checkout, use CPython 3.9+ and a C++17 compiler.

```sh
python -m pip install .
```

The installation command for the PyPI release is `python -m pip install rolling-mad`.
See the [usage guide](https://github.com/youp94/rolling-mad/blob/main/docs/index.md) for the streaming example and API reference.
The source is licensed under [Apache-2.0](https://github.com/youp94/rolling-mad/blob/main/LICENSE).

```python
from rolling_mad import RollingMAD, rolling_mad

print(rolling_mad([20, 21, 80, 22, 19, 23, 40], 5))  # [1, 1, 4]

window = RollingMAD(3, dtype="float64")
print(window.extend([1.0, 1.5]))  # []
print(window.push(2.0))           # 0.5
print(window.extend([2.5, 3.0]))  # [0.5, 0.5]
```

| dtype | Accepted measurements | Implementation |
|---|---|---|
| `auto` (default) | First integer selects int64; first floating-point value selects float64. The choice stays fixed. | Ordered samples |
| `int16` | Integers from −32,768 to 32,767 | Original adaptive counted/sorted implementation |
| `int64` | Signed 64-bit integers | Ordered samples with overflow-safe distance arithmetic |
| `float64` | Finite binary64 numbers; integer inputs convert to binary64 | Ordered samples using floating-point arithmetic |

Use explicit `float64` for mixed integer/float streams. Conversion to binary64 can round large integers; choose `int64` to preserve all integer precision. None, NaN, infinity and Python booleans are rejected. Widths are positive odd sample counts. Only completed windows produce outputs, and `push` returns None during warm-up. Each series needs its own instance. Valid values preceding an invalid one in an `extend` call remain consumed. Results are unscaled MADs, expressed in the input unit. The Python package has no third-party runtime dependencies. Historical speedups below apply only to the native 16-bit C++ benchmark.

## C++ use

Build and run the command-line utility.

```sh
g++ -O3 -std=c++17 mad_cli.cpp -o mad_cli
printf '20\n21\n80\n22\n24\n' | ./mad_cli 3
```

It prints 1, 1, and 2 on separate lines. Each input integer is one sample. Fractional observations must first be given an explicit integer unit by the caller. Even widths, missing samples, and duration-based windows need separate API semantics.

Include the header directly in a pipeline for sample-at-a-time processing.

```cpp
#include "rolling_mad.hpp"

rolling_mad::Window window(1023);
rolling_mad::Radius deviation;
for (std::int16_t x : samples) {
    if (window.push(x, deviation)) {
        consume(deviation);
    }
}
```

The batch entry point is `rolling_mad::compute(samples, width)`. To force one implementation, use `compute(samples, width, Mode::sorted)` or `Window(width, Mode::counted)` with the mode from the rolling_mad namespace. The default is automatic.

## How the implementation saves work

Let k = (W + 1)/2, m be the median, and C(r) the number of samples in [m − r, m + r]. The MAD is the smallest nonnegative r for which C(r) ≥ k. The counted implementation retains m, the number below m, r and C(r). Following one insertion and deletion, the cached radius is exact when C(r) ≥ k and either r is zero or C(r) minus the count on the boundary is below k. This test also handles ties. A shift in the median adjusts the covered interval before the test. Small changes use at most six local adjustments in each search. An indexed frequency tree handles larger changes exactly.

For small or widely dispersed windows, the sorted implementation retains the ordered samples. It moves only the span between the outgoing and incoming values, then finds the median distance by partitioning the sorted distances to either side of the median. The previous partition is tried first. These two implementations compute the same statistic.

Automatic selection uses the sorted implementation through width 31 and the counted implementation from width 4,095. In between, it samples 31 positions across the current window and selects the counted implementation if the difference between the 24th and eighth ordered observations is at most W in input units. It revisits that decision every max(512, 2W) samples. This policy is empirical and its performance depends on the units used. Accuracy is independent of the policy. A switch rebuilds the selected structure from the live window, so deployments needing strict per-event latency can force a mode.

For U = 65,536, the counted kernel retains roughly 512 KiB of counters plus a W-sample ring and uses O(log² U) time per update in the fallback case. The sorted kernel retains two W-sample arrays and can move O(W) values per update. These bounds apply to each initialized kernel. Rebuilding a sorted window costs O(W log W). The batch API also allocates the output vector. Each independent stream needs its own state.

## Reproduce the measurements

```sh
g++ -O3 -std=c++17 verify.cpp -o verify
./verify
g++ -O3 -std=c++17 bench.cpp -o bench
python3 prepare_inputs.py inputs
./bench inputs/*.i16
```

The C++ benchmark requires no external package. Python 3.9+ prepares the files. This repository includes two separately measured local SQLite traces with monotonic elapsed timestamps and raw query latencies in nanoseconds. The preparer converts latencies to integer units of 100 ns by flooring and rejects out-of-range values through its signed packing step. Every method receives the same resulting integers. The saved captures allow repeatable comparisons. `capture.py` can collect a fresh trace; `--held-out` uses a different seed, changing query ranges, and a different burst schedule.

The sorted-window baseline maintains a sorted vector using erase/insert, followed by a logarithmic partition search. The frequency-tree baseline searches for the median and radius anew after each changed sample. Both baselines reuse the previous answer when incoming and outgoing values match and store samples at the same 16-bit width as the optimized version. Each timed batch includes state setup, warm-up input, and emission to an output vector. File access, SQL capture and result comparison occur outside the timed region. Measurements use one untimed run and nine timed runs per implementation, with rotated execution order. The CSV reports the median milliseconds, N, W and output count. The recorded official run used a single pinned logical CPU, GCC 14.2.0 and -O3 on an x86-64 AMD EPYC 9V45 host. These are operator timings, not end-to-end application timings.

The pilot used sqlite_latency, uniform random data and the spoken front-left channel clip. After fixing the selection policy we also evaluated a second SQLite capture (sqlite_bursts), synthetic changes in value distribution (regime_shifts) and a camera shutter sound. SQLite captures came from a controlled, in-memory database. The optional audio cases are generated if ffmpeg and the freedesktop stereo sound theme are installed; input hashes are recorded in inputs.sha256. The camera clip has fewer than 16,383 samples. Across the six workloads there are 35 applicable benchmark configurations.

## Measured performance on the held-out SQLite trace

| Window | Faster baseline (ms) | Optimized (ms) | Speedup |
|---:|---:|---:|---:|
| 7 | 2.39 | 2.25 | 1.06× |
| 63 | 4.86 | 3.59 | 1.35× |
| 255 | 6.11 | 2.64 | 2.31× |
| 1,023 | 7.16 | 2.51 | 2.85× |
| 8,191 | 7.03 | 2.41 | 2.91× |
| 16,383 | 6.73 | 2.35 | 2.87× |

These are batch times for the same 100,000 readings. Each width produces a different number of full windows. Compare within rows. Very small timing differences can vary between runs and machines.

## Verification and external comparison

All outputs of all three timed implementations were compared on every benchmark run. Separately, `verify.cpp` uses an independent full-sort oracle on 184,900 windows. It checks the automatic and both forced modes, duplicates, endpoint values, empty/short streams, invalid widths and changes in distribution. AddressSanitizer and UndefinedBehaviorSanitizer were run with leak detection disabled because LeakSanitizer cannot run under ptrace in the benchmark environment.

DuckDB was unavailable on the measurement host. The optional script below checks every row against the native CLI and times a single-threaded DuckDB query over a preloaded table, including window ordering and a checksum reduction. The SQL benchmark has additional engine work compared with the C++ kernel. This script was syntax-checked; an actual DuckDB comparison remains outstanding.

```sh
python3 -m pip install duckdb
python3 compare_duckdb.py inputs/sqlite_bursts.i16 --cli ./mad_cli
```
