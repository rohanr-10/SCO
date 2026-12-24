#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

namespace sco {
inline constexpr std::size_t max_cache_policy_tokens = 1'048'576;
// The adapter must establish the actual cache contract for both choices.
// isolated_prefix: exact resident prefix at position zero, no other reuse,
// no eviction, and at least the final prompt token must be evaluated.
enum class CacheWorkMode : std::uint8_t { unknown, no_reuse, isolated_prefix };
enum class CacheWorkReason : std::uint8_t {
    disabled, unknown_cache, invalid_limits, invalid_input, no_token_reduction,
    no_work_savings, insufficient_savings, fewer_new_tokens
};
struct CacheWorkRequest {
    std::span<const std::int32_t> original{};
    std::span<const std::int32_t> candidate{};
    std::span<const std::int32_t> resident{};
    CacheWorkMode mode = CacheWorkMode::unknown;
    bool enabled = false;
};
struct CacheWorkLimits {
    std::size_t max_tokens_per_sequence = max_cache_policy_tokens;
    std::size_t minimum_saved_tokens = 1;
};
struct CacheWorkResult {
    CacheWorkReason reason = CacheWorkReason::disabled;
    std::size_t original_reused = 0;
    std::size_t candidate_reused = 0;
    std::size_t original_new = 0;
    std::size_t candidate_new = 0;
    [[nodiscard]] bool permits_candidate() const noexcept {
        return reason == CacheWorkReason::fewer_new_tokens;
    }
};
// Token-work proxy only, NOT a latency model or forwarding authorization.
// Host must bind all spans to the exact model, vocabulary, template, positions,
// execution options and reserved slot at dispatch; prevent mutation, eviction
// and races or abstain. Token equality cannot establish KV validity. No reuse
// mode requires both requests to evaluate every prompt token, resident empty.
// No allocations or callbacks. Counts populated only after validation.
// A positive result is only one input to the trusted verification assessor.
[[nodiscard]] CacheWorkResult assess_cache_work(const CacheWorkRequest & request,
    CacheWorkLimits limits = {}) noexcept;
} // namespace sco
