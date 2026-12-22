# Changelog

## 0.1.1 (2026-12-22)

- Grow the int16 buffer during warm-up to avoid allocating the full declared window upfront.
- Reject shallow and deep copies of streaming instances consistently.
- Improve the error message when an integer stream receives fractional data.
- Separate native implementation headers while retaining a generated standalone C++ header.
- Run Python tests across representative supported CPython versions and operating systems on pushes and pull requests.
- Verify the standalone native implementation and check for large relative performance regressions in CI.
- Document the int16 performance scope and add practical streaming examples and contribution instructions.

## 0.1.0

- Initial public release of the exact unscaled rolling MAD Python and C++ implementations.
- Supports positive odd sample-count windows, a streaming API and a batch API.
- Includes a bounded-domain optimization for signed 16-bit samples, with integer and floating-point support through the Python API.

