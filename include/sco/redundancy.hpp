#pragma once

#include "sco/history.hpp"

namespace sco {

inline constexpr std::size_t max_supported_comparison_bytes = 1024U * 1024U * 1024U;

struct RedundancyLimits {
    std::size_t max_records = 16'384;
    // Conservative charge per text comparison: min(lengths). Not a time quota.
    std::size_t max_comparison_bytes = 128U * 1024U * 1024U;
};

enum class RedundancyError : std::uint8_t {
    none, invalid_limits, invalid_history, record_limit, comparison_limit,
    allocation_failure
};

// Evidence of exact repeated record bytes, NOT proof of semantic equivalence,
// current applicability, instruction authority, or permission to omit text.
// IDs are scoped to the analyzed History instance and revision.
struct RepetitionGroup {
    Role role;
    RecordKind kind;
    std::vector<std::uint64_t> record_ids;
    bool operator==(const RepetitionGroup &) const = default;
};

struct RedundancyResult {
    RedundancyError error = RedundancyError::none;
    std::uint64_t revision = 0;
    std::size_t comparison_bytes = 0;
    std::vector<RepetitionGroup> groups;
    [[nodiscard]] bool ok() const noexcept { return error == RedundancyError::none; }
};

// Read-only snapshot analysis; caller must prevent concurrent mutation.
// Groups require at least two distinct source messages, matching roles, known
// record kinds and exact UTF-8 bytes. No normalization, fuzzy matching, state
// mutation or context removal. Failure returns no groups. Results are owned.
[[nodiscard]] RedundancyResult detect_repetition(const History & history,
                                                  RedundancyLimits limits = {}) noexcept;

} // namespace sco
