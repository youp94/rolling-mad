"""Three runnable examples of independent rolling MAD streams."""
from rolling_mad import RollingMAD, rolling_mad


def network_latency():
    """Track millisecond latency for each host; integers fit the int16 domain."""
    monitors = {}
    for host, latency_ms in [
        ("api", 98), ("db", 15), ("api", 100),
        ("db", 16), ("api", 180), ("db", 15),
    ]:
        if host not in monitors:
            monitors[host] = RollingMAD(3, dtype="int16")
        mad = monitors[host].push(latency_ms)
        if mad is not None:
            print(host, "latency MAD (ms)", mad)


def pipeline_batches():
    """Maintain one window across input batches of processing durations."""
    window = RollingMAD(3, dtype="int64")
    assert window.extend([100_000, 110_000]) == []
    result = window.extend([90_000, 120_000, 120_000])
    assert result == [10_000, 10_000, 0]
    print("Pipeline duration MAD (microseconds)", result)


def sensor_samples():
    """Keep fractional measurements in their original units."""
    result = rolling_mad([20.5, 20.75, 21.0, 25.0, 21.0], 3, dtype="float64")
    assert result == [0.25, 0.25, 0.0]
    print("Sensor MAD (degrees Celsius)", result)


if __name__ == "__main__":
    network_latency()
    pipeline_batches()
    sensor_samples()
