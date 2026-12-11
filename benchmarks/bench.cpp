#include "rolling_mad.hpp"
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <random>
#include <string>

using rolling_mad::Sample;
using rolling_mad::Radius;
using Samples = std::vector<Sample>;
using Answers = std::vector<Radius>;

int partition_radius(const Samples &a) {
    const int h = static_cast<int>(a.size() / 2), k = h + 1, m = a[h];
    auto left = [&](int j) { return m - a[h - j]; };
    auto right = [&](int j) { return a[h + j + 1] - m; };
    int lo = 1, hi = k;
    while (lo <= hi) {
        const int i = (lo + hi) / 2, j = k - i;
        if (j < h && left(i - 1) > right(j)) hi = i - 1;
        else if (j > 0 && i < k && right(j - 1) > left(i)) lo = i + 1;
        else return std::max(left(i - 1), j ? right(j - 1) : -1);
    }
    throw std::logic_error("missing partition");
}
Answers sorted_baseline(const Samples &x, int w) {
    Samples a(x.begin(), x.begin() + w);
    std::sort(a.begin(), a.end());
    Answers out;
    out.reserve(x.size() - w + 1);
    out.push_back(partition_radius(a));
    for (size_t i = w; i < x.size(); ++i) {
        if (x[i - w] != x[i]) {
            a.erase(std::lower_bound(a.begin(), a.end(), x[i - w]));
            a.insert(std::lower_bound(a.begin(), a.end(), x[i]), x[i]);
            out.push_back(partition_radius(a));
        } else out.push_back(out.back());
    }
    return out;
}

Answers tree_baseline(const Samples &x, int w) {
    // Baseline uses only the Fenwick tree, without the optimization's second histogram.
    std::vector<int> t(rolling_mad::domain + 1);
    auto add = [&](int v, int d) {
        for (int j = v + 32769; j <= rolling_mad::domain; j += j & -j) t[j] += d;
    };
    auto pref = [&](int end) {
        int k = 0;
        for (int j = std::clamp(end, 0, rolling_mad::domain); j; j -= j & -j) k += t[j];
        return k;
    };
    Answers out;
    out.reserve(x.size() - w + 1);
    const int rank = w / 2 + 1;
    for (size_t i = 0; i < x.size(); ++i) {
        if (i >= static_cast<size_t>(w) && x[i] == x[i - w]) {
            out.push_back(out.back());
            continue;
        }
        if (i >= static_cast<size_t>(w)) add(x[i-w], -1);
        add(x[i], 1);
        if (i + 1 < static_cast<size_t>(w)) continue;
        int m = 0, k = rank;
        for (int step = rolling_mad::domain; step; step /= 2) {
            const int j = m + step;
            if (j <= rolling_mad::domain && t[j] < k) { m = j; k -= t[j]; }
        }
        int lo = 0, hi = std::max(m, rolling_mad::domain - 1 - m);
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (pref(m + mid + 1) - pref(m - mid) >= rank) hi = mid; else lo = mid + 1;
        }
        out.push_back(lo);
    }
    return out;
}
Samples load(const std::string &path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot open " + path);

    Samples samples;
    for (int low; (low = input.get()) != EOF;) {
        const int high = input.get();
        if (high == EOF) throw std::runtime_error("incomplete int16 sample");
        const int value = low + 256 * high;
        samples.push_back(value >= 32768 ? value - 65536 : value);
    }
    return samples;
}

void benchmark(const std::string &path, const Samples &samples, int width) {
    using Clock = std::chrono::steady_clock;
    std::array<std::vector<double>, 3> times;

    // Rotate the implementation order. The first pass warms up each kernel.
    for (int repeat = -1; repeat < 9; ++repeat) {
        std::array<Answers, 3> answers;
        for (int offset = 0; offset < 3; ++offset) {
            const int method = (offset + repeat + 3) % 3;
            const auto start = Clock::now();
            switch (method) {
            case 0: answers[method] = sorted_baseline(samples, width); break;
            case 1: answers[method] = tree_baseline(samples, width); break;
            case 2: answers[method] = rolling_mad::compute(samples, width); break;
            }
            const auto stop = Clock::now();
            if (repeat >= 0) {
                times[method].push_back(std::chrono::duration<double, std::milli>(stop - start).count());
            }
        }
        if (answers[0] != answers[1] || answers[0] != answers[2]) {
            throw std::logic_error("benchmark mismatch");
        }
    }

    std::cout << path << ',' << samples.size() << ',' << width << ',' << samples.size() - width + 1;
    for (auto &measurements : times) {
        std::sort(measurements.begin(), measurements.end());
        std::cout << ',' << measurements[measurements.size() / 2];
    }
    std::cout << std::endl;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        std::cerr << "usage: bench data.i16 ...\n";
        return 1;
    }
    std::cout << "file,samples,window,outputs,sorted_ms,tree_ms,optimized_ms\n"
              << std::fixed << std::setprecision(4);
    for (int arg = 1; arg < argc; ++arg) {
        const auto samples = load(argv[arg]);
        for (int width : {7, 63, 255, 1023, 8191, 16383}) {
            if (samples.size() >= static_cast<std::size_t>(width)) {
                benchmark(argv[arg], samples, width);
            }
        }
    }
}
