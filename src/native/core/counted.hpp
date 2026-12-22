#pragma once
#include "types.hpp"

namespace rolling_mad {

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

} // namespace rolling_mad
