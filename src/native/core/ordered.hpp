#pragma once
#include "types.hpp"

namespace rolling_mad {

// Integer subtraction uses the unsigned domain so opposite int64 endpoints are safe.
template<class T> struct Distance {
    using type = typename std::make_unsigned<T>::type;
    static type between(T high, T low) { return static_cast<type>(high) - static_cast<type>(low); }
};
template<> struct Distance<double> {
    using type = double;
    static double between(double high, double low) { return high - low; }
};

template<class T>
class OrderedSamples {
    using D = typename Distance<T>::type;
    std::vector<T> a_;
    int split_;
    D radius_{};

    void update_radius() {
        const int mid = static_cast<int>(a_.size()) / 2, k = mid + 1;
        const T m = a_[mid];
        // Merge two implicit increasing lists of distances. The center belongs to the left.
        auto left = [&](int i){ return Distance<T>::between(m, a_[mid-i]); };
        auto right = [&](int i){ return Distance<T>::between(a_[mid+i+1], m); };
        int lo = 1, hi = k, i = split_;
        for (;;) {
            int j = k-i;
            if (j < mid && left(i-1) > right(j)) hi = i-1;
            else if (j > 0 && i < k && right(j-1) > left(i)) lo = i+1;
            else {
                radius_ = j ? std::max(left(i-1), right(j-1)) : left(i-1);
                split_ = i;
                return;
            }
            // Try an adjacent split before bisecting the remaining range.
            if (i == split_) i = std::clamp(i, lo, hi);
            else i = lo + (hi-lo)/2;
        }
    }
public:
    explicit OrderedSamples(const std::vector<T>& samples)
        : a_(samples), split_(static_cast<int>(samples.size())/4+1) {
        std::sort(a_.begin(),a_.end());
        update_radius();
    }
    D value() const { return radius_; }
    void replace(T old_value, T new_value) {
        // Shift only the values strictly between the two insertion positions.
        if (old_value < new_value) {
            auto pos = std::upper_bound(a_.begin(), a_.end(), old_value) - 1;
            auto end = std::lower_bound(pos+1, a_.end(), new_value);
            std::move(pos+1, end, pos);
            *(end-1) = new_value;
        } else {
            auto pos = std::lower_bound(a_.begin(), a_.end(), old_value);
            auto dest = std::upper_bound(a_.begin(), pos, new_value);
            std::move_backward(dest, pos, pos+1);
            *dest = new_value;
        }
        update_radius();
    }
};

using SortedState = OrderedSamples<Sample>;

} // namespace rolling_mad
