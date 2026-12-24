#pragma once

#include "sco/context.hpp"

#include <optional>

namespace sco {

inline constexpr std::size_t max_supported_records = 262'144;

struct HistoryLimits {
    Limits messages{};
    std::size_t max_records = 16'384;
};

// Labels are caller assertions, not verified facts or instruction authority.
// In particular, a label must never elevate its source message's role.
enum class RecordKind : std::uint8_t { unknown, fact, constraint, preference, request, observation };

struct SemanticRecord {
    std::uint64_t record_id = 0;
    std::uint64_t source_id = 0;
    std::size_t begin = 0; // inclusive UTF-8 byte offset
    std::size_t end = 0;   // exclusive UTF-8 byte offset
    RecordKind kind = RecordKind::unknown;
    bool operator==(const SemanticRecord &) const = default;
};

enum class StateError : std::uint8_t {
    none, invalid_limits, invalid_input, too_many_records, invalid_record_id,
    invalid_record_kind, unknown_source, invalid_span, allocation_failure
};

struct StateResult {
    StateError error = StateError::none;
    Error input_error = Error::none;
    std::size_t error_index = no_message_index;
    [[nodiscard]] bool ok() const noexcept { return error == StateError::none; }
};

// One append-only, in-memory conversation. No implicit extraction, deletion,
// deduplication, or precedence resolution. External synchronization is required
// for access to the same instance when any thread can mutate it.
class History final {
public:
    explicit History(HistoryLimits limits = {}) noexcept;
    History(const History &) = delete;
    History & operator=(const History &) = delete;
    History(History &&) = delete;
    History & operator=(History &&) = delete;

    [[nodiscard]] bool valid_configuration() const noexcept { return valid_; }
    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }
    [[nodiscard]] std::size_t text_bytes() const noexcept { return text_bytes_; }

    // Borrowed outputs: do not retain across a mutating call or destruction.
    [[nodiscard]] std::span<const Message> messages() const noexcept { return messages_; }
    [[nodiscard]] std::span<const SemanticRecord> records() const noexcept { return records_; }
    [[nodiscard]] const Message * find_source(std::uint64_t source_id) const noexcept;
    [[nodiscard]] std::optional<std::string_view> record_text(std::uint64_t record_id) const noexcept;

    // Batches commit in full or not at all. Error indices are batch-relative.
    // Input views may refer to existing history during this call, but not be
    // retained afterwards. Empty successful batches do not change revision.
    [[nodiscard]] StateResult append(std::span<const MessageView> input) noexcept;
    [[nodiscard]] StateResult annotate(std::span<const SemanticRecord> input) noexcept;

private:
    HistoryLimits limits_;
    bool valid_;
    std::uint64_t revision_ = 0;
    std::size_t text_bytes_ = 0;
    std::vector<Message> messages_;
    std::vector<SemanticRecord> records_;
};

} // namespace sco
