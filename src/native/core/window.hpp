#pragma once
#include "counted.hpp"
#include "ordered.hpp"

namespace rolling_mad {

enum class Mode { automatic, sorted, counted };

// Push signed 16-bit values in arrival order. Emit full trailing odd-sized windows.
class Window {
    int width_;
    Mode mode_;
    std::vector<Sample> ring_;
    int next_ = 0;
    long long until_check_ = 0;
    std::unique_ptr<SortedState> sorted_;
    std::unique_ptr<CountState> counted_;

    bool choose_counts() const {
        if (mode_ != Mode::automatic) return mode_ == Mode::counted;
        if (width_ <= 31) return false;
        if (width_ >= 4095) return true;
        // Use the middle half of a small spread-out sample to estimate local value density.
        std::array<int,31> probe;
        for (size_t i=0; i<probe.size(); ++i)
            probe[i] = ring_[i * static_cast<size_t>(width_) / probe.size()];
        std::sort(probe.begin(),probe.end());
        return probe[23]-probe[7] <= width_;
    }
    void choose_state() {
        if (choose_counts()) {
            if (!counted_) {
                counted_ = std::make_unique<CountState>(ring_);
                sorted_.reset();
            }
        } else if (!sorted_) {
            sorted_ = std::make_unique<SortedState>(ring_);
            counted_.reset();
        }
        until_check_ = mode_ == Mode::automatic && width_ > 31 && width_ < 4095
            ? std::max(512LL, 2LL*width_) : std::numeric_limits<long long>::max();
    }
public:
    explicit Window(int width, Mode mode=Mode::automatic) : width_(width), mode_(mode) {
        if (width <= 0 || width % 2 == 0) throw std::invalid_argument("window width must be positive and odd");
    }
    bool push(Sample value, Radius &answer) {
        // Grow during warm-up so memory follows the samples actually received.
        if (ring_.size() < static_cast<std::size_t>(width_)) {
            ring_.push_back(value);
            if (ring_.size() < static_cast<std::size_t>(width_)) return false;
            try {
                choose_state();
            } catch (...) {
                ring_.pop_back();
                throw;
            }
        } else {
            const Sample old_value = ring_[next_];
            ring_[next_] = value;
            if (++next_ == width_) next_ = 0;
            if (old_value != value) {
                if (counted_) counted_->replace(old_value, value);
                else sorted_->replace(old_value, value);
            }
            if (--until_check_ == 0) choose_state();
        }
        answer = counted_ ? counted_->value() : sorted_->value();
        return true;
    }
};
inline std::vector<Radius> compute(const std::vector<Sample>& data, int width, Mode mode=Mode::automatic) {
    if (width <= 0 || width % 2 == 0) throw std::invalid_argument("window width must be positive and odd");
    if (data.size() < static_cast<std::size_t>(width)) return {};
    Window state(width, mode);
    std::vector<Radius> result;
    result.reserve(data.size() - width + 1);
    Radius answer;
    for (Sample x : data) if (state.push(x, answer)) result.push_back(answer);
    return result;
}

} // namespace rolling_mad
