#pragma once

#include "sco/redundancy.hpp"

namespace sco {

// A caller-declared slot is local to this history. No implicit global scope,
// scope inheritance, role precedence or natural-language interpretation.
struct SlotKey {
    std::uint64_t scope_id = 0;
    std::uint64_t key_id = 0;
    bool operator==(const SlotKey &) const = default;
};

enum class UpdateKind : std::uint8_t { assertion, replacement };

// The entire record span represents the declared value. A replacement must
// name one earlier, still-active declaration in the same role/kind/slot.
// These are caller assertions, not verified semantic facts.
struct SlotDeclaration {
    std::uint64_t record_id = 0;
    SlotKey slot{};
    UpdateKind update = UpdateKind::assertion;
    std::uint64_t replaces = 0;
};

struct ResolutionLimits {
    std::size_t max_declarations = 16'384;
    std::size_t max_comparison_bytes = 128U * 1024U * 1024U;
};

enum class ResolutionError : std::uint8_t {
    none, invalid_limits, invalid_history, stale_revision, declaration_limit,
    invalid_declaration, duplicate_record, unknown_record, unsupported_kind,
    invalid_replacement, comparison_limit, allocation_failure
};

struct ReplacementEdge {
    std::uint64_t previous;
    std::uint64_t replacement;
    bool operator==(const ReplacementEdge &) const = default;
};

struct SlotState {
    Role role;
    RecordKind kind;
    SlotKey slot;
    // Distinct active byte values, NOT proof of a logical contradiction.
    bool multiple_values = false;
    std::vector<std::uint64_t> active_records;
    std::vector<ReplacementEdge> replacements;
    bool operator==(const SlotState &) const = default;
};

struct ResolutionResult {
    ResolutionError error = ResolutionError::none;
    std::uint64_t revision = 0;
    std::size_t error_index = no_message_index;
    std::size_t comparison_bytes = 0;
    std::vector<SlotState> slots;
    [[nodiscard]] bool ok() const noexcept { return error == ResolutionError::none; }
};

// Read-only analysis of explicitly declared slots at the expected revision.
// Results are scoped to the originating History instance (caller binds it).
// Caller prevents concurrent mutation and keeps declarations immutable.
// Only fact/constraint/preference records are supported. Unlisted records
// remain unclassified. No context is removed, rewritten or authorized for
// removal. Failure returns no slots or partial results.
[[nodiscard]] ResolutionResult resolve_slots(const History & history,
    std::uint64_t expected_revision, std::span<const SlotDeclaration> declarations,
    ResolutionLimits limits = {}) noexcept;

} // namespace sco
