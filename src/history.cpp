#include "sco/history.hpp"

#include <algorithm>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace sco {
namespace {

StateResult fail(StateError error, std::size_t index = no_message_index,
                 Error input_error = Error::none) noexcept {
    return {error, input_error, index};
}

StateResult input_fail(Error error, std::size_t index = no_message_index) noexcept {
    return fail(error == Error::allocation_failure ? StateError::allocation_failure : StateError::invalid_input,
                index, error);
}

bool valid_kind(RecordKind kind) noexcept {
    switch (kind) {
        case RecordKind::unknown:
        case RecordKind::fact:
        case RecordKind::constraint:
        case RecordKind::preference:
        case RecordKind::request:
        case RecordKind::observation: return true;
    }
    return false;
}

bool boundary(std::string_view text, std::size_t index) noexcept {
    return index == text.size() ||
           (index < text.size() && (static_cast<unsigned char>(text[index]) & 0xC0U) != 0x80U);
}

// Geometric growth, with requested capacity bounded by the configured ceiling.
// Standard containers may allocate more capacity than requested.
template<class T>
void reserve_for(std::vector<T> & values, std::size_t needed, std::size_t limit) {
    if (needed <= values.capacity()) return;
    const auto growth = values.capacity() + std::min(values.capacity(), limit - values.capacity());
    values.reserve(std::max(needed, growth));
}

static_assert(std::is_nothrow_move_constructible_v<Message>);
static_assert(std::is_nothrow_copy_constructible_v<SemanticRecord>);

} // namespace

History::History(HistoryLimits limits) noexcept
    : limits_(limits), valid_(limits.max_records > 0 && limits.max_records <= max_supported_records &&
                             prepare_context({}, limits.messages).ok()) {}

const Message * History::find_source(std::uint64_t source_id) const noexcept {
    const auto it = std::lower_bound(messages_.begin(), messages_.end(), source_id,
        [](const Message & m, std::uint64_t id) { return m.source_id < id; });
    return it != messages_.end() && it->source_id == source_id ? &*it : nullptr;
}

std::optional<std::string_view> History::record_text(std::uint64_t record_id) const noexcept {
    const auto it = std::lower_bound(records_.begin(), records_.end(), record_id,
        [](const SemanticRecord & r, std::uint64_t id) { return r.record_id < id; });
    if (it == records_.end() || it->record_id != record_id) return std::nullopt;
    const auto * source = find_source(it->source_id);
    if (source == nullptr || it->begin >= it->end || it->end > source->text.size()) return std::nullopt;
    return std::string_view(source->text).substr(it->begin, it->end - it->begin);
}

StateResult History::append(std::span<const MessageView> input) noexcept {
    if (!valid_) return fail(StateError::invalid_limits);
    if (input.size() > limits_.messages.max_messages - messages_.size()) return input_fail(Error::too_many_messages);
    if (input.empty()) return {};
    if (!messages_.empty() && input.front().source_id <= messages_.back().source_id) {
        return input_fail(Error::invalid_source_id, 0);
    }
    // Validate cumulative byte limits before allocating any staged messages.
    auto remaining = limits_.messages.max_total_bytes - text_bytes_;
    for (std::size_t i = 0; i < input.size(); ++i) {
        if (input[i].text.size() > limits_.messages.max_message_bytes) return input_fail(Error::message_too_large, i);
        if (input[i].text.size() > remaining) return input_fail(Error::total_too_large, i);
        remaining -= input[i].text.size();
    }
    auto staged = prepare_context(input, limits_.messages);
    if (!staged.ok()) return input_fail(staged.error, staged.error_index);
    try {
        reserve_for(messages_, messages_.size() + staged.messages.size(), limits_.messages.max_messages);
    } catch (const std::bad_alloc &) {
        return fail(StateError::allocation_failure);
    } catch (const std::length_error &) {
        return fail(StateError::allocation_failure);
    }
    // Capacity is available and Message moves cannot throw. All borrowed input
    // was copied before reserve, including views of this history's own text.
    for (auto & message : staged.messages) messages_.push_back(std::move(message));
    text_bytes_ += staged.text_bytes;
    ++revision_;
    return {};
}

StateResult History::annotate(std::span<const SemanticRecord> input) noexcept {
    if (!valid_) return fail(StateError::invalid_limits);
    if (input.size() > limits_.max_records - records_.size()) return fail(StateError::too_many_records);
    if (input.empty()) return {};
    auto previous = records_.empty() ? std::uint64_t{0} : records_.back().record_id;
    for (std::size_t i = 0; i < input.size(); ++i) {
        const auto & r = input[i];
        if (r.record_id <= previous) return fail(StateError::invalid_record_id, i);
        previous = r.record_id;
        if (!valid_kind(r.kind)) return fail(StateError::invalid_record_kind, i);
        const auto * source = find_source(r.source_id);
        if (source == nullptr) return fail(StateError::unknown_source, i);
        if (r.begin >= r.end || r.end > source->text.size() ||
            !boundary(source->text, r.begin) || !boundary(source->text, r.end)) {
            return fail(StateError::invalid_span, i);
        }
    }
    try {
        // Valid IDs cannot alias existing record storage (all existing IDs are
        // <= previous committed ID). Stage nevertheless for an explicit copy.
        std::vector<SemanticRecord> staged(input.begin(), input.end());
        reserve_for(records_, records_.size() + staged.size(), limits_.max_records);
        for (const auto & record : staged) records_.push_back(record);
    } catch (const std::bad_alloc &) {
        return fail(StateError::allocation_failure);
    } catch (const std::length_error &) {
        return fail(StateError::allocation_failure);
    }
    ++revision_;
    return {};
}

} // namespace sco
