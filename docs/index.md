---
title: rolling-mad
lang: en
---

Calculate the exact, unscaled rolling median absolute deviation (MAD) for each full trailing window of numeric observations. Use one instance per ordered series, such as one database query or one pipeline stage. The result uses the same units as the input.

## Installation

For the PyPI release, install the distribution with `python -m pip install rolling-mad`. Import it in Python as `rolling_mad`. To install from a source checkout, use `python -m pip install .` with CPython 3.9 or later and a C++17 compiler. A compatible prebuilt wheel skips compilation.

## Five query timings

```python
from rolling_mad import rolling_mad

latency_ms = [98, 99, 100, 101, 140]
assert rolling_mad(latency_ms, 5) == [1]
```

The median is 100 ms. The distances from 100 are 2, 1, 0, 1 and 40 ms. Their median is **1 ms**. A single slow request can coexist with a small MAD. Track timeouts separately when individual failures matter.

## Keep a window across batches

```python
from rolling_mad import RollingMAD

window = RollingMAD(5)
assert window.extend([98, 99, 100]) == []
assert window.push(101) is None
assert window.push(140) == 1
assert window.extend([102, 103]) == [1, 1]
```

Once the window fills, each new observation replaces the oldest. Five observations can span any duration. For timestamped records, order the data before feeding it in.

## Python API

- `rolling_mad(values, window_size, *, dtype="auto")` consumes an iterable and returns a list with one result per complete window. For N input values and window size W, its length is max(0, N − W + 1).
- `RollingMAD(window_size, *, dtype="auto")` creates a stream. Choose a positive odd sample count up to 2,147,483,647.
- `push(value)` returns `None` during warm-up, then one integer or floating-point MAD per sample.
- `extend(values)` returns the completed results from this call and keeps state for the next call. If an item is invalid, the call raises and earlier valid items remain consumed.

| dtype | Accepted samples |
|---|---|
| `auto` | An integer first sample selects `int64`. A floating-point first sample selects `float64`. The chosen type stays fixed. |
| `int16` | Integers from −32,768 to 32,767. Select this mode explicitly for the optimized 16-bit implementation. The published speedups apply only to this type. |
| `int64` | Signed 64-bit integers. Integer inputs and distances retain their integer precision. |
| `float64` | Finite numbers convertible to binary64. Use for mixed integer and floating-point streams. Large integers may round. |

Each instance owns one stream. Copying a `RollingMAD` instance with either `copy.copy` or `copy.deepcopy` raises `TypeError`. Create a new instance for another series.

Handle missing samples before calling the package. It rejects `None`, booleans, NaN and infinity. A MAD of zero is valid, for example when most values in a window are identical.

## Practical applications

- Network monitoring: keep one window per host, endpoint or probe, with integer latency units that fit the selected dtype.
- Data pipelines: keep one window per stage and feed batches in arrival order. Use `int64` for large integer durations.
- Sensor monitoring: use `float64` for fractional readings, and retain the original measurement units.

The MAD indicates local variation and can support robust monitoring thresholds. It is not an anomaly classifier by itself. See the [runnable streaming examples](https://github.com/youp94/rolling-mad/blob/main/examples/streaming.py).

## C++ use

Build and run the command-line utility.

```sh
mkdir -p build
g++ -O3 -std=c++17 -I. tools/mad_cli.cpp -o build/mad_cli
printf '20\n21\n80\n22\n24\n' | ./build/mad_cli 3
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

## Performance and reproducibility

On a held-out trace of 100,000 SQLite query timings converted to signed 16-bit values, the native kernel took **2.51 ms** at window size 1,023. The faster of the two native baselines took **7.16 ms** on the same inputs. Those timings measure the C++ calculation with 16-bit samples. Through Python, the same trace took about 5 ms with `dtype="int16"` at every tested window size. The default `int64` type keeps a sorted window instead and took about 10 ms at window size 1,023 and 40 ms at 16,383.

The [benchmark guide](https://github.com/youp94/rolling-mad/tree/main/benchmarks) contains the reproduction commands, reference implementations and recorded results. The [technical note](https://github.com/youp94/rolling-mad/blob/main/rolling-mad-draft.pdf) explains the algorithm.
