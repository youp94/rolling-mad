import copy
import itertools
import math
import random
import sys
import unittest
from statistics import median

from rolling_mad import RollingMAD, rolling_mad


def oracle(values, width):
    result = []
    for i in range(width, len(values) + 1):
        window = values[i - width:i]
        center = median(window)
        result.append(median(abs(x - center) for x in window))
    return result


class PackageTests(unittest.TestCase):
    def test_example_and_empty(self):
        self.assertEqual(rolling_mad([20, 21, 80, 22, 19, 23, 40], 5), [1, 1, 4])
        self.assertEqual(rolling_mad(iter(()), 1), [])
        self.assertEqual(rolling_mad(iter([1, 2]), 3), [])
        self.assertEqual(rolling_mad([3.5], 1), [0.0])

    def test_large_ints_and_float_extremes(self):
        end = 2**63
        samples = [-end, end - 1, 0, end - 2, -end + 1, 1, -1]
        self.assertEqual(rolling_mad(samples, 3), oracle(samples, 3))
        large = [2**60, 2**60 + 1, 2**60 + 2]
        self.assertEqual(rolling_mad(large, 3), [1])
        limit = sys.float_info.max
        floats = [-limit, limit, 0.0, limit, -limit, math.nextafter(0.0, 1.0)]
        self.assertEqual(rolling_mad(floats, 3), oracle(floats, 3))

    def test_exhaustive(self):
        for values in itertools.product((-7, 0, 9), repeat=6):
            for w in (1, 3, 5):
                expected = oracle(values, w)
                for dtype in ("int16", "int64", "float64"):
                    self.assertEqual(rolling_mad(values, w, dtype=dtype), expected)

    def test_streaming_and_batch(self):
        rng = random.Random(173)
        for kind, values in (
            ("int16", [rng.randrange(-32768, 32768) for _ in range(5200)]),
            ("int64", [rng.randrange(-2**63, 2**63) for _ in range(600)]),
            ("float64", [rng.randrange(-40, 40) / 7.0 for _ in range(600)])):
            for w in (3, 33, 71):
                expected = oracle(values, w)
                self.assertEqual(rolling_mad(iter(values), w, dtype=kind), expected)
                win = RollingMAD(w, dtype=kind)
                out = win.extend(values[:12])
                for x in values[12:50]:
                    answer = win.push(x)
                    if answer is not None:
                        out.append(answer)
                out.extend(win.extend(iter(values[50:])))
                self.assertEqual(out, expected)
        self.assertEqual(rolling_mad(values[:4], 5), [])

    def test_invalid_and_recovery(self):
        for w in (-1, 0, 2, 2**31+1):
            with self.assertRaises(ValueError):
                RollingMAD(w)
        for w in (True, 3.4):
            with self.assertRaises(TypeError):
                RollingMAD(w)
        with self.assertRaises(ValueError):
            RollingMAD(3, dtype="date")
        for dtype, bad, error in [("int16", 40000, OverflowError), ("int64", 2**70, OverflowError),
                                  ("float64", float('nan'), ValueError),
                                  ("float64", float('inf'), ValueError),
                                  ("float64", None, TypeError), ("int64", 1.5, TypeError),
                                  ("int64", False, TypeError)]:
            win = RollingMAD(3, dtype=dtype)
            win.push(2)
            with self.assertRaises(error):
                win.extend([6, bad])
            self.assertEqual(win.push(8), 2)
        win = RollingMAD(1)
        with self.assertRaises(TypeError):
            win.push(None)
        self.assertEqual(win.push(5), 0)
        self.assertIsInstance(win.push(3), int)
        self.assertEqual(rolling_mad([1, 2.5, 4], 3, dtype="float64"), [1.5])

    def test_copy_and_large_window(self):
        for dtype in ("auto", "int16", "int64", "float64"):
            for values in ([], [1], [1, 2, 100]):
                win = RollingMAD(3, dtype=dtype)
                win.extend(values)
                for copier in (copy.copy, copy.deepcopy):
                    with self.assertRaisesRegex(TypeError, "cannot be copied"):
                        copier(win)
        # No large allocation during warm-up, on any implementation.
        for dtype in ("int16", "int64", "float64"):
            self.assertIsNone(RollingMAD(2**31 - 1, dtype=dtype).push(1))


if __name__ == "__main__":
    unittest.main()
