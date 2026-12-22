#pragma once
#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>
#include <type_traits>

namespace rolling_mad {

// Intermediate differences of two signed 16-bit samples can reach 65,535.
using Sample = std::int16_t;
using Radius = std::uint16_t;
constexpr int domain = 65536;

} // namespace rolling_mad
