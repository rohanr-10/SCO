// Bounded offline adapter for the existing cache-work policy. Not a live cache reader.
#include <sco/cache_policy.hpp>
#include <array>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

int main() {
    constexpr std::size_t limit = 7168;
    constexpr std::size_t max_bytes = 3 * limit * 12 + 128;
    std::vector<char> bytes(max_bytes + 1);
    std::cin.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    const auto size = std::cin.gcount();
    if (!std::cin.eof() || std::cin.bad() || size <= 0 || static_cast<std::size_t>(size) > max_bytes) return 2;
    std::istringstream input(std::string(bytes.data(), static_cast<std::size_t>(size)));
    unsigned mode = 0;
    if (!(input >> mode) || mode > 1) return 2;
    std::array<std::vector<std::int32_t>,3> seq;
    for (auto & s : seq) {
        std::size_t n = 0;
        if (!(input >> n) || n > limit) return 2;
        s.resize(n);
        for (auto & id : s) if (!(input >> id) || id < 0) return 2;
    }
    input >> std::ws;
    if (!input.eof() || seq[0].empty() || seq[1].empty() || (mode == 0 && !seq[2].empty())) return 2;
    const auto r = sco::assess_cache_work({seq[0],seq[1],seq[2], mode == 0 ? sco::CacheWorkMode::no_reuse : sco::CacheWorkMode::isolated_prefix,true}, {limit,1});
    std::cout << "{\"original_reused\":" << r.original_reused << ",\"candidate_reused\":" << r.candidate_reused
              << ",\"original_new\":" << r.original_new << ",\"candidate_new\":" << r.candidate_new
              << ",\"permits_candidate\":" << (r.permits_candidate()?"true":"false") << "}\n";
    return std::cout ? 0 : 1;
}
