#include "sco/redundancy.hpp"

#include <algorithm>
#include <new>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace sco {
namespace {
struct Entry {
    Role role;
    RecordKind kind;
    std::string_view text;
    std::uint64_t source;
    std::uint64_t record;
};
struct BudgetExceeded {};

// Charge the maximum common prefix length before each comparison, including
// grouping. Use unsigned byte order independently of platform char signedness.
int compare_key(const Entry & a, const Entry & b, std::size_t & used, std::size_t limit) {
    if (a.role != b.role) return a.role < b.role ? -1 : 1;
    if (a.kind != b.kind) return a.kind < b.kind ? -1 : 1;
    const auto charge = std::min(a.text.size(), b.text.size());
    if (charge > limit - used) throw BudgetExceeded{};
    used += charge;
    return a.text.compare(b.text);
}

RedundancyResult failure(RedundancyError error, std::uint64_t revision, std::size_t used = 0) noexcept {
    return {error, revision, used, {}};
}
} // namespace

RedundancyResult detect_repetition(const History & history, RedundancyLimits limits) noexcept {
    const auto revision = history.revision();
    if (limits.max_records == 0 || limits.max_records > max_supported_records ||
        limits.max_comparison_bytes == 0 || limits.max_comparison_bytes > max_supported_comparison_bytes) {
        return failure(RedundancyError::invalid_limits, revision);
    }
    if (!history.valid_configuration()) return failure(RedundancyError::invalid_history, revision);
    if (history.records().size() > limits.max_records) return failure(RedundancyError::record_limit, revision);
    RedundancyResult result{RedundancyError::none, revision, 0, {}};
    try {
        std::vector<Entry> entries;
        entries.reserve(history.records().size());
        for (const auto & record : history.records()) {
            if (record.kind == RecordKind::unknown) continue;
            const auto * source = history.find_source(record.source_id);
            if (source == nullptr || record.begin >= record.end || record.end > source->text.size()) {
                return failure(RedundancyError::invalid_history, revision);
            }
            entries.push_back({source->role, record.kind,
                std::string_view(source->text).substr(record.begin, record.end - record.begin),
                record.source_id, record.record_id});
        }
        // Fixed bottom-up merge schedule: comparison counts and budget
        // decisions do not depend on the standard library sorting strategy.
        std::vector<Entry> scratch(entries.size());
        const auto less = [&](const Entry & a, const Entry & b) {
            const auto cmp = compare_key(a, b, result.comparison_bytes, limits.max_comparison_bytes);
            if (cmp != 0) return cmp < 0;
            return std::tie(a.source, a.record) < std::tie(b.source, b.record);
        };
        for (std::size_t width = 1; width < entries.size(); width *= 2) {
            for (std::size_t start = 0; start < entries.size(); start += 2 * width) {
                const auto mid = std::min(start + width, entries.size());
                const auto stop = std::min(start + 2 * width, entries.size());
                auto left = start;
                auto right = mid;
                for (auto dst = start; dst < stop; ++dst) {
                    if (left < mid && (right == stop || !less(entries[right], entries[left]))) {
                        scratch[dst] = entries[left++];
                    } else {
                        scratch[dst] = entries[right++];
                    }
                }
            }
            entries.swap(scratch);
        }
        for (std::size_t begin = 0; begin < entries.size();) {
            auto end = begin + 1;
            while (end < entries.size() &&
                   compare_key(entries[begin], entries[end], result.comparison_bytes, limits.max_comparison_bytes) == 0) {
                ++end;
            }
            // Sources are ordered inside a key group, so endpoints suffice.
            if (entries[begin].source != entries[end - 1].source) {
                RepetitionGroup group{entries[begin].role, entries[begin].kind, {}};
                group.record_ids.reserve(end - begin);
                for (auto i = begin; i < end; ++i) group.record_ids.push_back(entries[i].record);
                result.groups.push_back(std::move(group));
            }
            begin = end;
        }
    } catch (const BudgetExceeded &) {
        return failure(RedundancyError::comparison_limit, revision, result.comparison_bytes);
    } catch (const std::bad_alloc &) {
        return failure(RedundancyError::allocation_failure, revision, result.comparison_bytes);
    } catch (const std::length_error &) {
        return failure(RedundancyError::allocation_failure, revision, result.comparison_bytes);
    }
    return result;
}
} // namespace sco
