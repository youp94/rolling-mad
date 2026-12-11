#pragma once

#include "rolling_mad.hpp"

#include <cstddef>
#include <memory>
#include <vector>

namespace rolling_mad {

// For int64 and float64 streams, keep samples in arrival order for eviction
// and in sorted order for computing the radius.
template<class T>
class OrderedWindow {
public:
    explicit OrderedWindow(int width) : width_(static_cast<std::size_t>(width)) {}

    bool push(T value, typename Distance<T>::type &radius) {
        if (!ordered_) {
            ring_.push_back(value);
            if (ring_.size() < width_) {
                return false;
            }
            try {
                ordered_ = std::make_unique<OrderedSamples<T>>(ring_);
            } catch (...) {
                ring_.pop_back();
                throw;
            }
        } else {
            const T outgoing = ring_[next_];
            if (outgoing != value) {
                ordered_->replace(outgoing, value);
            }
            ring_[next_] = value;
            if (++next_ == ring_.size()) {
                next_ = 0;
            }
        }

        radius = ordered_->value();
        return true;
    }

private:
    std::size_t width_;
    std::vector<T> ring_;
    std::size_t next_ = 0;
    std::unique_ptr<OrderedSamples<T>> ordered_;
};

} // namespace rolling_mad
