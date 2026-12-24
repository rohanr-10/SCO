#include "sco/cache_policy.hpp"
#include <algorithm>

namespace sco {
namespace {
bool valid_tokens(std::span<const std::int32_t> tokens) noexcept {
    return std::all_of(tokens.begin(), tokens.end(), [](std::int32_t id) { return id >= 0; });
}
std::size_t reused(std::span<const std::int32_t> prompt,
                   std::span<const std::int32_t> resident) noexcept {
    const auto limit = std::min(prompt.size()-1, resident.size());
    std::size_t n = 0;
    while (n < limit && prompt[n] == resident[n]) ++n;
    return n;
}
}
CacheWorkResult assess_cache_work(const CacheWorkRequest & request, CacheWorkLimits limits) noexcept {
    CacheWorkResult result;
    if (!request.enabled) return result;
    if (limits.max_tokens_per_sequence == 0 || limits.max_tokens_per_sequence > max_cache_policy_tokens ||
        limits.minimum_saved_tokens == 0 || limits.minimum_saved_tokens > limits.max_tokens_per_sequence) {
        result.reason = CacheWorkReason::invalid_limits;
        return result;
    }
    if (request.mode == CacheWorkMode::unknown) {
        result.reason = CacheWorkReason::unknown_cache;
        return result;
    }
    if ((request.mode != CacheWorkMode::no_reuse && request.mode != CacheWorkMode::isolated_prefix) ||
        request.original.empty() || request.candidate.empty() ||
        request.original.size() > limits.max_tokens_per_sequence ||
        request.candidate.size() > limits.max_tokens_per_sequence ||
        request.resident.size() > limits.max_tokens_per_sequence ||
        (request.mode == CacheWorkMode::no_reuse && !request.resident.empty()) ||
        !valid_tokens(request.original) || !valid_tokens(request.candidate) || !valid_tokens(request.resident)) {
        result.reason = CacheWorkReason::invalid_input;
        return result;
    }
    if (request.mode == CacheWorkMode::isolated_prefix) {
        result.original_reused = reused(request.original,request.resident);
        result.candidate_reused = reused(request.candidate,request.resident);
    }
    result.original_new = request.original.size()-result.original_reused;
    result.candidate_new = request.candidate.size()-result.candidate_reused;
    if (request.candidate.size() >= request.original.size()) result.reason = CacheWorkReason::no_token_reduction;
    else if (result.candidate_new >= result.original_new) result.reason = CacheWorkReason::no_work_savings;
    else if (result.original_new-result.candidate_new < limits.minimum_saved_tokens) result.reason = CacheWorkReason::insufficient_savings;
    else result.reason = CacheWorkReason::fewer_new_tokens;
    return result;
}
} // namespace sco
