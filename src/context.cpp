#include "sco/context.hpp"

#include <new>
#include <stdexcept>

namespace sco {
namespace {

bool valid_limits(const Limits & l) noexcept {
    return l.max_messages > 0 && l.max_messages <= max_supported_messages &&
           l.max_message_bytes > 0 && l.max_message_bytes <= max_supported_message_bytes &&
           l.max_total_bytes > 0 && l.max_total_bytes <= max_supported_total_bytes &&
           l.max_message_bytes <= l.max_total_bytes;
}

bool valid_role(Role role) noexcept {
    switch (role) {
        case Role::system:
        case Role::developer:
        case Role::user:
        case Role::assistant:
        case Role::tool: return true;
    }
    return false;
}

// Validate Unicode scalar encodings without normalizing or rewriting bytes.
// Reject embedded NUL to avoid accidental truncation in downstream C APIs.
bool valid_text(std::string_view s) noexcept {
    const auto byte = [&s](std::size_t i) noexcept {
        return static_cast<unsigned char>(s[i]);
    };
    std::size_t i = 0;
    while (i < s.size()) {
        const auto lead = byte(i);
        if (lead == 0) return false;
        if (lead < 0x80U) { ++i; continue; }
        std::size_t n = 0;
        unsigned char second_min = 0x80U;
        unsigned char second_max = 0xBFU;
        if (lead >= 0xC2U && lead <= 0xDFU) {
            n = 2;
        } else if (lead >= 0xE0U && lead <= 0xEFU) {
            n = 3;
            if (lead == 0xE0U) second_min = 0xA0U;
            if (lead == 0xEDU) second_max = 0x9FU;
        } else if (lead >= 0xF0U && lead <= 0xF4U) {
            n = 4;
            if (lead == 0xF0U) second_min = 0x90U;
            if (lead == 0xF4U) second_max = 0x8FU;
        } else {
            return false;
        }
        if (s.size() - i < n) return false;
        const auto second = byte(i + 1);
        if (second < second_min || second > second_max) return false;
        for (std::size_t j = 2; j < n; ++j) {
            const auto c = byte(i + j);
            if (c < 0x80U || c > 0xBFU) return false;
        }
        i += n;
    }
    return true;
}

Result reject(Error error, std::size_t index = no_message_index) noexcept {
    Result result;
    result.error = error;
    result.error_index = index;
    return result;
}

} // namespace

Result prepare_context(std::span<const MessageView> input, Limits limits) noexcept {
    if (!valid_limits(limits)) return reject(Error::invalid_limits);
    if (input.size() > limits.max_messages) return reject(Error::too_many_messages);

    std::size_t total = 0;
    std::uint64_t previous_id = 0;
    for (std::size_t i = 0; i < input.size(); ++i) {
        const auto & m = input[i];
        if (m.source_id <= previous_id) return reject(Error::invalid_source_id, i);
        previous_id = m.source_id;
        if (!valid_role(m.role)) return reject(Error::invalid_role, i);
        if (m.kind != MessageKind::plain_text || m.role == Role::tool) {
            return reject(Error::unsupported_message, i);
        }
        if (m.text.size() > limits.max_message_bytes) return reject(Error::message_too_large, i);
        if (m.text.size() > limits.max_total_bytes - total) return reject(Error::total_too_large, i);
        if (!valid_text(m.text)) return reject(Error::invalid_text, i);
        total += m.text.size();
    }

    // Validate the entire request before allocating any output. The local
    // result is destroyed on allocation failure; no partial output escapes.
    try {
        Result result;
        result.messages.reserve(input.size());
        for (const auto & m : input) {
            result.messages.push_back({m.source_id, m.role, std::string(m.text)});
        }
        result.text_bytes = total;
        result.status = Status::passthrough;
        return result;
    } catch (const std::bad_alloc &) {
        return reject(Error::allocation_failure);
    } catch (const std::length_error &) {
        return reject(Error::allocation_failure);
    }
}

} // namespace sco
