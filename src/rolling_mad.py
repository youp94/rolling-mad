"""Exact rolling median absolute deviation over complete, odd-sized windows."""
import operator

import _rolling_mad

__version__ = "0.1.1"
__all__ = ["RollingMAD", "rolling_mad"]


class RollingMAD:
    """Keep one trailing window. push() returns None until the window fills.

    dtype accepts 'auto', 'int16', 'int64' or 'float64'. Auto selects int64
    for an integer first sample and float64 otherwise. The type then stays fixed.
    Use int16 explicitly for the adaptive integer kernel. Use float64 explicitly
    for a stream mixing integers and floats. Non-finite values are rejected.
    """

    def __init__(self, window_size, *, dtype="auto"):
        if isinstance(window_size, bool):
            raise TypeError("window_size must be an integer")
        width = operator.index(window_size)
        if not 1 <= width <= 2**31 - 1 or width % 2 == 0:
            raise ValueError("window_size must be a positive odd 32-bit integer")
        if dtype not in ("auto", "int16", "int64", "float64"):
            raise ValueError("dtype must be auto, int16, int64 or float64")
        self._width = width
        self._dtype = dtype
        self._state = None

    def __copy__(self):
        # A shallow copy would share the native window with the original.
        raise TypeError("RollingMAD instances cannot be copied")

    def __deepcopy__(self, memo):
        raise TypeError("RollingMAD instances cannot be copied")

    def _start(self, value):
        kind = self._dtype
        if kind == "auto":
            try:
                operator.index(value)
            except TypeError:
                kind = "float64"
            else:
                kind = "int64"
        state = _rolling_mad.new(self._width, kind)
        result = _rolling_mad.push(state, value)
        self._state = state
        return result

    def push(self, value):
        """Consume one measurement. Return the MAD or None during warm-up."""
        if self._state is None:
            return self._start(value)
        return _rolling_mad.push(self._state, value)

    def extend(self, values):
        """Consume an iterable and return completed MADs. State spans calls.

        On an invalid measurement, earlier valid measurements remain consumed;
        the offending measurement does not change the state.
        """
        it = iter(values)
        if self._state is not None:
            return _rolling_mad.extend(self._state, it)
        try:
            first = next(it)
        except StopIteration:
            return []
        first_result = self._start(first)
        rest = _rolling_mad.extend(self._state, it)
        if first_result is not None:
            rest.insert(0, first_result)
        return rest


def rolling_mad(values, window_size, *, dtype="auto"):
    """Return one unscaled MAD for each full trailing window of values."""
    return RollingMAD(window_size, dtype=dtype).extend(values)
