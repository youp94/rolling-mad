# Contributing

Bug reports, reproducible benchmarks and contributions are welcome. For correctness reports, include the values, window width, dtype, expected MAD and actual output. For performance reports, include the hardware, compiler, sample count and input distribution.

## Development setup

Use CPython 3.9 or newer and a C++17 compiler. From a checkout:

```sh
python -m venv .venv
# Activate the environment for your platform, then:
python -m pip install .
python -I tests/test_package.py
python -I examples/streaming.py
```

The Python interface is in `src/rolling_mad.py` and the bindings are in `src/native/bindings.cpp`. Edit the native algorithm in `src/native/core/` and regenerate the public header before testing.

```sh
python tools/generate_header.py
python tools/generate_header.py --check
mkdir -p build
g++ -O3 -std=c++17 -I. tests/verify.cpp -o build/verify
./build/verify
```

The compiler commands use GCC. Equivalent C++17 commands work with Clang or MSVC. Reinstall the Python package after editing native code.

## Before submitting changes

- Add regression tests for bug fixes or new features.
- Preserve the exact unscaled MAD definition and document any API changes.
- Keep benchmark inputs and methodology reproducible. See [benchmarks/README.md](benchmarks/README.md).
- Update the changelog and documentation when behavior changes.
- Verify the generated public header and run the tests.

Contributions are made under the project's [Apache-2.0 license](LICENSE).
