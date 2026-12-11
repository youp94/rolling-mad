# rolling-mad

Calculate the median absolute deviation (MAD) of a moving window as numeric samples arrive. The Python API and C++17 implementation emit one unscaled result per complete window, in the same units as the input.

## Install

```sh
python -m pip install rolling-mad
```

## Use it

```python
from rolling_mad import RollingMAD, rolling_mad

# Five query timings in milliseconds. Their median is 100 ms and their MAD is 1 ms.
assert rolling_mad([98, 99, 100, 101, 140], 5) == [1]

# Keep a trailing window when measurements arrive across batches.
window = RollingMAD(3, dtype="float64")
assert window.extend([1.0, 1.5]) == []
assert window.push(2.0) == 0.5
assert window.extend([2.5, 3.0]) == [0.5, 0.5]
```

Choose a positive odd window size in samples. Use one window per independent series. The default infers the numeric type from the first sample. Choose `int16` explicitly for the optimized signed 16-bit implementation or `float64` for mixed integer and floating-point samples.

[Documentation and API reference](https://rolling-mad.readthedocs.io/en/latest/) · [PyPI](https://pypi.org/project/rolling-mad/) · [Apache-2.0 license](https://github.com/youp94/rolling-mad/blob/main/LICENSE)

## Work on the package

The Python API lives in `src/rolling_mad.py`, with its CPython bindings in `src/native/`. For direct C++ use, include the standalone `rolling_mad.hpp` header. The sample CLI is in `tools/`, correctness tests are in `tests/`, and the benchmarks and captured data are in `benchmarks/`.

From a checkout, build with CPython 3.9+ and a C++17 compiler, then run the Python suite. The C++ commands below use GCC.

```sh
python -m pip install .
python -I tests/test_package.py

mkdir -p build
g++ -O3 -std=c++17 -I. tests/verify.cpp -o build/verify
./build/verify
```

The benchmark guide explains the algorithm, native baselines, and how to reproduce the measurements. [Benchmark guide](https://github.com/youp94/rolling-mad/tree/main/benchmarks) · [Technical note (PDF)](https://github.com/youp94/rolling-mad/blob/main/rolling-mad-draft.pdf)
