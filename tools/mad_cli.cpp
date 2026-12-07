#include "rolling_mad.hpp"
#include <charconv>
#include <iostream>
#include <string_view>

// Read one signed integer per sample from stdin, emit one MAD per full window.
int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "Usage: mad_cli ODD_WIDTH < readings.txt\n"; return 2; }
    try {
        int width;
        std::string_view arg(argv[1]);
        auto parsed = std::from_chars(arg.data(), arg.data()+arg.size(), width);
        if (parsed.ec != std::errc{} || parsed.ptr != arg.data()+arg.size())
            throw std::invalid_argument("invalid window width");
        rolling_mad::Window w(width);
        std::ios::sync_with_stdio(false);
        std::cin.tie(nullptr);
        std::string token;
        while (std::cin >> token) {
            int x;
            auto p = std::from_chars(token.data(),token.data()+token.size(),x);
            if (p.ec!=std::errc{} || p.ptr!=token.data()+token.size() || x < -32768 || x > 32767)
                throw std::invalid_argument("expected a signed 16-bit integer");
            rolling_mad::Radius result;
            if (w.push(static_cast<rolling_mad::Sample>(x),result)) std::cout<<result<<'\n';
        }
        if (std::cin.bad() || !std::cout) throw std::runtime_error("stream error");
    } catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
