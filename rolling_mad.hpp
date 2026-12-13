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

class Frequencies {
    std::array<int, domain + 1> tree_{};
    std::array<int, domain> freq_{};
public:
    void add(int value, int delta) {
        freq_[value] += delta;
        for (int i = value + 1; i <= domain; i += i & -i)
            tree_[i] += delta;
    }
    int frequency(int value) const {
        return value >= 0 && value < domain ? freq_[value] : 0;
    }
    int prefix(int end) const { // number of values strictly below end
        int count = 0;
        for (int i = std::clamp(end, 0, domain); i; i -= i & -i)
            count += tree_[i];
        return count;
    }
    int select(int rank) const { // one-based rank
        int index = 0;
        for (int step = domain; step; step /= 2) {
            const int next = index + step;
            if (next <= domain && tree_[next] < rank) {
                index = next;
                rank -= tree_[next];
            }
        }
        return index;
    }
    int covered(int center, int radius) const {
        return prefix(center + radius + 1) - prefix(center - radius);
    }
    int boundary(int center, int radius) const {
        return frequency(center - radius) + (radius ? frequency(center + radius) : 0);
    }
};

inline int first_radius(const Frequencies &f, int center, int rank, int lo, int hi) {
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (f.covered(center, mid) >= rank) hi = mid;
        else lo = mid + 1;
    }
    return lo;
}

// Count samples in the current median-centered interval and its boundary.
class CountState {
    static constexpr int local_limit = 6;
    std::unique_ptr<Frequencies> f_;
    int rank_;
    int center_ = 0, below_ = 0, radius_ = 0, covered_ = 0;

    void update_center() {
        if (below_ < rank_ && below_ + f_->frequency(center_) >= rank_) return;
        if (below_ >= rank_) {
            for (int i = 0; i < local_limit; ++i) {
                below_ -= f_->frequency(--center_);
                if (below_ < rank_) return;
            }
        } else {
            for (int i = 0; i < local_limit; ++i) {
                below_ += f_->frequency(center_++);
                if (below_ + f_->frequency(center_) >= rank_) return;
            }
        }
        center_ = f_->select(rank_);
        below_ = f_->prefix(center_);
    }

    void shift_interval(int previous) {
        if (center_ == previous) return;
        if (std::abs(center_ - previous) > local_limit) {
            covered_ = f_->covered(center_, radius_);
            return;
        }
        while (previous < center_) {
            covered_ -= f_->frequency(previous - radius_);
            covered_ += f_->frequency(previous + radius_ + 1);
            ++previous;
        }
        while (previous > center_) {
            covered_ -= f_->frequency(previous + radius_);
            covered_ += f_->frequency(previous - radius_ - 1);
            --previous;
        }
    }

    void update_radius() {
        if (covered_ < rank_) {
            for (int i = 0; i < local_limit; ++i) {
                covered_ += f_->boundary(center_, ++radius_);
                if (covered_ >= rank_) return;
            }
            radius_ = first_radius(*f_, center_, rank_, radius_ + 1,
                                   std::max(center_, domain - 1 - center_));
        } else {
            for (int i = 0; i < local_limit; ++i) {
                if (radius_ == 0) return;
                int smaller = covered_ - f_->boundary(center_, radius_);
                if (smaller < rank_) return;
                --radius_;
                covered_ = smaller;
            }
            radius_ = first_radius(*f_, center_, rank_, 0, radius_);
        }
        covered_ = f_->covered(center_, radius_);
    }
public:
    explicit CountState(const std::vector<Sample> &samples)
        : f_(std::make_unique<Frequencies>()), rank_(static_cast<int>(samples.size()) / 2 + 1) {
        for (Sample x : samples) f_->add(int(x) + 32768, 1);
        center_ = f_->select(rank_);
        below_ = f_->prefix(center_);
        radius_ = first_radius(*f_, center_, rank_, 0, std::max(center_, domain - 1 - center_));
        covered_ = f_->covered(center_, radius_);
    }
    Radius value() const { return static_cast<Radius>(radius_); }
    void replace(Sample old_value, Sample new_value) {
        const int leaving = int(old_value) + 32768, incoming = int(new_value) + 32768;
        f_->add(leaving, -1);
        f_->add(incoming, 1);
        int previous = center_;
        below_ += (incoming < center_) - (leaving < center_);
        covered_ += (std::abs(incoming - center_) <= radius_) - (std::abs(leaving - center_) <= radius_);
        update_center();
        shift_interval(previous);
        update_radius();
    }
};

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
