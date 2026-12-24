#include "sco/resolution.hpp"

#include <algorithm>
#include <new>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace sco {
namespace {
struct Entry {
    SlotDeclaration declaration;
    std::size_t input_index;
    Role role;
    RecordKind kind;
    std::uint64_t source;
    std::string_view value;
    bool active = false;
};

auto key(const Entry & e) noexcept {
    return std::tuple{e.role, e.kind, e.declaration.slot.scope_id, e.declaration.slot.key_id};
}

ResolutionResult fail(ResolutionError error, std::uint64_t revision,
                      std::size_t index = no_message_index, std::size_t bytes = 0) noexcept {
    return {error, revision, index, bytes, {}};
}
} // namespace

ResolutionResult resolve_slots(const History & history, std::uint64_t expected_revision,
    std::span<const SlotDeclaration> declarations, ResolutionLimits limits) noexcept {
    const auto revision = history.revision();
    if (limits.max_declarations == 0 || limits.max_declarations > max_supported_records ||
        limits.max_comparison_bytes == 0 || limits.max_comparison_bytes > max_supported_comparison_bytes) {
        return fail(ResolutionError::invalid_limits, revision);
    }
    if (!history.valid_configuration()) return fail(ResolutionError::invalid_history, revision);
    if (revision != expected_revision) return fail(ResolutionError::stale_revision, revision);
    if (declarations.size() > limits.max_declarations) return fail(ResolutionError::declaration_limit, revision);
    ResolutionResult result{ResolutionError::none, revision, no_message_index, 0, {}};
    try {
        const auto records = history.records();
        std::vector<Entry> entries;
        entries.reserve(declarations.size());
        for (std::size_t i = 0; i < declarations.size(); ++i) {
            const auto & d = declarations[i];
            if (d.record_id == 0 || d.slot.scope_id == 0 || d.slot.key_id == 0 ||
                (d.update != UpdateKind::assertion && d.update != UpdateKind::replacement) ||
                (d.update == UpdateKind::assertion && d.replaces != 0) ||
                (d.update == UpdateKind::replacement && (d.replaces == 0 || d.replaces == d.record_id))) {
                return fail(ResolutionError::invalid_declaration, revision, i);
            }
            const auto record = std::lower_bound(records.begin(), records.end(), d.record_id,
                [](const SemanticRecord & r, std::uint64_t id) { return r.record_id < id; });
            if (record == records.end() || record->record_id != d.record_id) {
                return fail(ResolutionError::unknown_record, revision, i);
            }
            if (record->kind != RecordKind::fact && record->kind != RecordKind::constraint &&
                record->kind != RecordKind::preference) {
                return fail(ResolutionError::unsupported_kind, revision, i);
            }
            const auto * source = history.find_source(record->source_id);
            if (source == nullptr || record->begin >= record->end || record->end > source->text.size()) {
                return fail(ResolutionError::invalid_history, revision, i);
            }
            entries.push_back({d, i, source->role, record->kind, record->source_id,
                std::string_view(source->text).substr(record->begin, record->end - record->begin), false});
        }
        std::sort(entries.begin(), entries.end(), [](const Entry & a, const Entry & b) {
            return std::tie(a.declaration.record_id, a.input_index) < std::tie(b.declaration.record_id, b.input_index);
        });
        for (std::size_t i = 1; i < entries.size(); ++i) {
            if (entries[i - 1].declaration.record_id == entries[i].declaration.record_id) {
                return fail(ResolutionError::duplicate_record, revision, entries[i].input_index);
            }
        }
        // Stable entry storage, separate indices for chronological processing.
        std::vector<std::size_t> order;
        order.reserve(entries.size());
        for (std::size_t i = 0; i < entries.size(); ++i) order.push_back(i);
        std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            const auto & x = entries[a];
            const auto & y = entries[b];
            return std::tuple{key(x), x.source, x.declaration.record_id} <
                   std::tuple{key(y), y.source, y.declaration.record_id};
        });
        for (std::size_t begin = 0; begin < order.size();) {
            const auto & first = entries[order[begin]];
            auto end = begin + 1;
            while (end < order.size() && key(first) == key(entries[order[end]])) ++end;
            SlotState slot{first.role, first.kind, first.declaration.slot, false, {}, {}};
            for (auto i = begin; i < end; ++i) {
                auto & e = entries[order[i]];
                if (e.declaration.update == UpdateKind::replacement) {
                    const auto target = std::lower_bound(entries.begin(), entries.end(), e.declaration.replaces,
                        [](const Entry & a, std::uint64_t id) { return a.declaration.record_id < id; });
                    if (target == entries.end() || target->declaration.record_id != e.declaration.replaces ||
                        key(*target) != key(e) || target->source >= e.source || !target->active) {
                        return fail(ResolutionError::invalid_replacement, revision, e.input_index, result.comparison_bytes);
                    }
                    target->active = false;
                    slot.replacements.push_back({target->declaration.record_id, e.declaration.record_id});
                }
                e.active = true;
            }
            const Entry * representative = nullptr;
            for (auto i = begin; i < end; ++i) {
                const auto & e = entries[order[i]];
                if (!e.active) continue;
                slot.active_records.push_back(e.declaration.record_id);
                if (representative == nullptr) representative = &e;
                else if (!slot.multiple_values) {
                    const auto charge = std::min(representative->value.size(), e.value.size());
                    if (charge > limits.max_comparison_bytes - result.comparison_bytes) {
                        return fail(ResolutionError::comparison_limit, revision, e.input_index, result.comparison_bytes);
                    }
                    result.comparison_bytes += charge;
                    slot.multiple_values = representative->value != e.value;
                }
            }
            result.slots.push_back(std::move(slot));
            begin = end;
        }
    } catch (const std::bad_alloc &) {
        return fail(ResolutionError::allocation_failure, revision, no_message_index, result.comparison_bytes);
    } catch (const std::length_error &) {
        return fail(ResolutionError::allocation_failure, revision, no_message_index, result.comparison_bytes);
    }
    return result;
}
} // namespace sco
