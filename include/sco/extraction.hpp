#pragma once

#include "sco/history.hpp"

namespace sco {

// Stable grammar-v1 field identifiers, NOT SlotKey IDs. Scope and slot
// mapping remain host decisions. Only whole-message user preferences match.
enum class PreferenceField : std::uint8_t {
    programming_language = 1, database, build_system, editor_theme, indentation
};
enum class PreferenceForm : std::uint8_t { statement, change_hint };
inline constexpr std::uint32_t preference_grammar_version = 1;

struct PreferenceCandidate {
    SemanticRecord record; // proposed full-message annotation, not committed
    PreferenceField field;
    PreferenceForm form;
    std::size_t value_begin; // source-relative byte offsets, never normalized
    std::size_t value_end;
    bool operator==(const PreferenceCandidate &) const = default;
};

struct ExtractionLimits {
    std::size_t max_messages = 4'096;
    std::size_t max_candidates = 4'096;
    std::size_t max_text_bytes = 16U * 1024U * 1024U;
};

enum class ExtractionError : std::uint8_t {
    none, invalid_limits, invalid_history, stale_revision, invalid_cursor,
    message_limit, candidate_limit, text_limit, record_id_exhausted, allocation_failure
};

struct ExtractionRequest {
    std::uint64_t expected_revision = 0;
    // Zero scans all history; otherwise must identify an existing message.
    // The host is responsible for retaining any earlier results it needs.
    std::uint64_t after_source = 0;
};

struct ExtractionResult {
    ExtractionError error = ExtractionError::none;
    std::uint64_t revision = 0;
    std::size_t scanned_messages = 0;
    std::size_t scanned_text_bytes = 0;
    std::uint64_t through_source = 0;
    std::vector<PreferenceCandidate> candidates;
    [[nodiscard]] bool ok() const noexcept { return error == ExtractionError::none; }
};

// Read-only, bounded grammar recognition. Unknown text and non-user roles
// abstain. Already annotated sources abstain. No scope, authority, replacement
// or omission is inferred. Candidate IDs are valid only at this exact History
// and revision; the host must review them and synchronize before annotating.
// A successful scan does not certify that other messages are irrelevant.
// Failure returns no candidates and no advanced cursor.
[[nodiscard]] ExtractionResult extract_preferences(const History & history,
    ExtractionRequest request, ExtractionLimits limits = {}) noexcept;

// Opt-in grammar v2. Identical contracts to v1, with additional explicit
// whole-message preference forms. No automatic approval or scope inference.
inline constexpr std::uint32_t extended_preference_grammar_version = 2;
[[nodiscard]] ExtractionResult extract_preferences_extended(const History & history,
    ExtractionRequest request, ExtractionLimits limits = {}) noexcept;

// Trusted host attestation of an actual personal preference in a managed
// elicitation flow, never inferred solely from message text. The caller
// binds these local IDs to this History and synchronizes access.
struct PreferenceElicitation {
    std::uint64_t question_source = 0;
    std::uint64_t answer_source = 0;
    PreferenceField field{};
};
enum class ElicitationError : std::uint8_t {
    none, invalid_limits, invalid_history, stale_revision, event_limit,
    invalid_event, unsupported_answer, already_annotated, text_limit,
    record_id_exhausted, allocation_failure
};
struct ElicitationResult {
    ElicitationError error = ElicitationError::none;
    std::uint64_t revision = 0;
    std::size_t error_index = no_message_index;
    std::vector<PreferenceCandidate> candidates;
    [[nodiscard]] bool ok() const noexcept { return error == ElicitationError::none; }
};
[[nodiscard]] std::string_view preference_question(PreferenceField field) noexcept;
// Read-only and atomic. Requires adjacent canonical assistant question and
// user answer; accepts an allowlisted short answer (optional final period)
// or matching explicit statement. No implicit scope, update or omission.
// max_messages and max_text_bytes count both messages in each event.
[[nodiscard]] ElicitationResult extract_elicited_preferences(const History & history,
    std::uint64_t expected_revision, std::span<const PreferenceElicitation> events,
    ExtractionLimits limits = {}) noexcept;

} // namespace sco
