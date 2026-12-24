#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sco {

enum class Role : std::uint8_t { system, developer, user, assistant, tool };
enum class MessageKind : std::uint8_t { plain_text, structured };

// Borrowed input. The caller retains the complete original request, including
// fields not represented here. It must explicitly opt into plain_text only
// when no other fields would be lost. The default is unsupported.
struct MessageView {
    std::uint64_t source_id = 0;
    Role role = Role::user;
    std::string_view text;
    MessageKind kind = MessageKind::structured;
};

// Owned, byte-preserving output for the supported plain-text contract.
struct Message {
    std::uint64_t source_id;
    Role role;
    std::string text;
    bool operator==(const Message &) const = default;
};

inline constexpr std::size_t max_supported_messages = 65'536;
inline constexpr std::size_t max_supported_message_bytes = 8U * 1024U * 1024U;
inline constexpr std::size_t max_supported_total_bytes = 64U * 1024U * 1024U;

struct Limits {
    std::size_t max_messages = 4'096;
    std::size_t max_message_bytes = 4U * 1024U * 1024U;
    std::size_t max_total_bytes = 16U * 1024U * 1024U;
};

enum class Status : std::uint8_t { passthrough, rejected };
enum class Error : std::uint8_t {
    none, invalid_limits, too_many_messages, invalid_source_id,
    invalid_role, unsupported_message, message_too_large,
    total_too_large, invalid_text, allocation_failure
};

inline constexpr std::size_t no_message_index = std::numeric_limits<std::size_t>::max();

struct Result {
    Status status = Status::rejected;
    Error error = Error::none;
    std::size_t error_index = no_message_index;
    std::size_t text_bytes = 0;
    std::vector<Message> messages;

    [[nodiscard]] bool ok() const noexcept { return status == Status::passthrough && error == Error::none; }
};

// Phase 1 production-path contract: validate and preserve, never optimize yet.
// Does not mutate inputs. On rejection the output is empty, with an error code.
// Caller must never forward rejected output as a successful empty conversation.
// Concurrent calls are independent if callers keep borrowed inputs immutable.
[[nodiscard]] Result prepare_context(std::span<const MessageView> input,
                                     Limits limits = {}) noexcept;

} // namespace sco
