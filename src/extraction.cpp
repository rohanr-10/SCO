#include "sco/extraction.hpp"

#include <algorithm>
#include <array>
#include <new>
#include <stdexcept>

namespace sco {
namespace {
using namespace std::literals;
using F = PreferenceField;
using P = PreferenceForm;
struct Rule {
    F field;
    P form;
    std::string_view prefix;
    std::string_view suffix;
};
constexpr std::array rules{
    Rule{F::programming_language,P::statement,"My preferred programming language is ","."},
    Rule{F::programming_language,P::statement,"I prefer "," as my programming language."},
    Rule{F::programming_language,P::change_hint,"My preferred programming language is now ","."},
    Rule{F::database,P::statement,"My preferred database is ","."},
    Rule{F::database,P::statement,"I prefer "," as my database."},
    Rule{F::database,P::change_hint,"My preferred database is now ","."},
    Rule{F::build_system,P::statement,"My preferred build system is ","."},
    Rule{F::build_system,P::statement,"I prefer "," as my build system."},
    Rule{F::build_system,P::change_hint,"My preferred build system is now ","."},
    Rule{F::editor_theme,P::statement,"My preferred editor theme is ","."},
    Rule{F::editor_theme,P::statement,"I prefer "," as my editor theme."},
    Rule{F::editor_theme,P::change_hint,"My preferred editor theme is now ","."},
    Rule{F::indentation,P::statement,"My preferred indentation is ","."},
    Rule{F::indentation,P::statement,"I prefer "," for indentation."},
    Rule{F::indentation,P::change_hint,"My preferred indentation is now ","."}
};

constexpr std::array extended_rules{
    Rule{F::programming_language,P::statement,"My programming language of choice is ","."},
    Rule{F::programming_language,P::statement,"I prefer to use "," for programming."},
    Rule{F::database,P::statement,"My database of choice is ","."},
    Rule{F::database,P::statement,"I prefer to use "," as my database."},
    Rule{F::build_system,P::statement,"My build system of choice is ","."},
    Rule{F::build_system,P::statement,"I prefer to use "," as my build system."},
    Rule{F::editor_theme,P::statement,"I prefer "," in my editor."},
    Rule{F::indentation,P::statement,"I prefer indenting with ","."}
};

template<std::size_t N>
bool contains(const std::array<std::string_view,N> & values, std::string_view value) noexcept {
    return std::find(values.begin(),values.end(),value) != values.end();
}
bool allowed(F field, std::string_view value) noexcept {
    switch (field) {
        case F::programming_language: return contains(std::array{"C"sv,"C++"sv,"C#"sv,"Python"sv,"Java"sv,
            "JavaScript"sv,"TypeScript"sv,"Rust"sv,"Go"sv,"Kotlin"sv,"Swift"sv,"Ruby"sv,"PHP"sv},value);
        case F::database: return contains(std::array{"PostgreSQL"sv,"MySQL"sv,"SQLite"sv,"MariaDB"sv,
            "SQL Server"sv,"MongoDB"sv,"Redis"sv},value);
        case F::build_system: return contains(std::array{"CMake"sv,"Meson"sv,"Bazel"sv,"Make"sv,"Gradle"sv,"Maven"sv},value);
        case F::editor_theme: return contains(std::array{"dark mode"sv,"light mode"sv},value);
        case F::indentation: return contains(std::array{"tabs"sv,"2 spaces"sv,"4 spaces"sv,"8 spaces"sv},value);
    }
    return false;
}

template<std::size_t N>
std::optional<PreferenceCandidate> recognize(const Message & source, const std::array<Rule,N> & grammar) noexcept {
    const std::string_view text = source.text;
    for (const auto & r : grammar) {
        if (text.size() <= r.prefix.size()+r.suffix.size() ||
            !text.starts_with(r.prefix) || !text.ends_with(r.suffix)) continue;
        const auto end = text.size()-r.suffix.size();
        const auto value = text.substr(r.prefix.size(),end-r.prefix.size());
        if (allowed(r.field,value)) {
            return PreferenceCandidate{{0,source.source_id,0,text.size(),RecordKind::preference},
                r.field,r.form,r.prefix.size(),end};
        }
    }
    return std::nullopt;
}

ExtractionResult fail(ExtractionError error, std::uint64_t revision,
    std::size_t messages = 0, std::size_t bytes = 0) noexcept {
    return {error,revision,messages,bytes,0,{}};
}

ExtractionResult extract_impl(const History & history, ExtractionRequest request,
    ExtractionLimits limits, bool extended) noexcept {
    const auto revision = history.revision();
    if (limits.max_messages == 0 || limits.max_messages > max_supported_messages ||
        limits.max_candidates == 0 || limits.max_candidates > max_supported_messages ||
        limits.max_text_bytes == 0 || limits.max_text_bytes > max_supported_total_bytes) {
        return fail(ExtractionError::invalid_limits,revision);
    }
    if (!history.valid_configuration()) return fail(ExtractionError::invalid_history,revision);
    if (revision != request.expected_revision) return fail(ExtractionError::stale_revision,revision);
    const auto messages = history.messages();
    const auto records = history.records();
    auto start = messages.begin();
    if (request.after_source != 0) {
        start = std::lower_bound(messages.begin(),messages.end(),request.after_source,
            [](const Message & m,std::uint64_t id){return m.source_id<id;});
        if (start == messages.end() || start->source_id != request.after_source) {
            return fail(ExtractionError::invalid_cursor,revision);
        }
        ++start;
    }
    const auto remaining = messages.empty() ? std::size_t{0} :
        static_cast<std::size_t>(messages.end()-start);
    if (remaining > limits.max_messages) return fail(ExtractionError::message_limit,revision);
    ExtractionResult result{ExtractionError::none,revision,0,0,request.after_source,{}};
    try {
        // Record IDs are monotonic but source IDs need not be. Index every
        // existing annotation, including unknown and partial ones, to abstain.
        std::vector<std::uint64_t> annotated;
        annotated.reserve(records.size());
        for (const auto & r : records) annotated.push_back(r.source_id);
        std::sort(annotated.begin(),annotated.end());
        annotated.erase(std::unique(annotated.begin(),annotated.end()),annotated.end());
        auto last_id = records.empty() ? std::uint64_t{0} : records.back().record_id;
        result.candidates.reserve(std::min(remaining,limits.max_candidates));
        for (auto it=start; it!=messages.end(); ++it) {
            const auto & m=*it;
            if (m.text.size() > limits.max_text_bytes-result.scanned_text_bytes) {
                return fail(ExtractionError::text_limit,revision,result.scanned_messages,result.scanned_text_bytes);
            }
            ++result.scanned_messages;
            result.scanned_text_bytes+=m.text.size();
            result.through_source=m.source_id;
            if (m.role!=Role::user || std::binary_search(annotated.begin(),annotated.end(),m.source_id)) continue;
            auto proposal=recognize(m,rules);
            if (!proposal && extended) proposal=recognize(m,extended_rules);
            if (!proposal) continue;
            if (result.candidates.size()>=limits.max_candidates) {
                return fail(ExtractionError::candidate_limit,revision,result.scanned_messages,result.scanned_text_bytes);
            }
            if (last_id==std::numeric_limits<std::uint64_t>::max()) {
                return fail(ExtractionError::record_id_exhausted,revision,result.scanned_messages,result.scanned_text_bytes);
            }
            proposal->record.record_id=++last_id;
            result.candidates.push_back(*proposal);
        }
    } catch (const std::bad_alloc &) {
        return fail(ExtractionError::allocation_failure,revision,result.scanned_messages,result.scanned_text_bytes);
    } catch (const std::length_error &) {
        return fail(ExtractionError::allocation_failure,revision,result.scanned_messages,result.scanned_text_bytes);
    }
    return result;
}
} // namespace

ExtractionResult extract_preferences(const History & history, ExtractionRequest request,
    ExtractionLimits limits) noexcept {
    return extract_impl(history,request,limits,false);
}

ExtractionResult extract_preferences_extended(const History & history, ExtractionRequest request,
    ExtractionLimits limits) noexcept {
    return extract_impl(history,request,limits,true);
}
std::string_view preference_question(PreferenceField field) noexcept {
    switch (field) {
        case F::programming_language: return "Which programming language do you prefer?";
        case F::database: return "Which database do you prefer?";
        case F::build_system: return "Which build system do you prefer?";
        case F::editor_theme: return "Which editor theme do you prefer?";
        case F::indentation: return "Which indentation do you prefer?";
    }
    return {};
}

ElicitationResult extract_elicited_preferences(const History & history,
    std::uint64_t expected_revision, std::span<const PreferenceElicitation> events,
    ExtractionLimits limits) noexcept {
    const auto revision = history.revision();
    using E = ElicitationError;
    const auto reject = [revision](E error, std::size_t index = no_message_index) noexcept {
        return ElicitationResult{error, revision, index, {}};
    };
    if (limits.max_messages == 0 || limits.max_messages > max_supported_messages ||
        limits.max_candidates == 0 || limits.max_candidates > max_supported_messages ||
        limits.max_text_bytes == 0 || limits.max_text_bytes > max_supported_total_bytes)
        return reject(E::invalid_limits);
    if (!history.valid_configuration()) return reject(E::invalid_history);
    if (revision != expected_revision) return reject(E::stale_revision);
    if (events.size() > limits.max_candidates || events.size() > limits.max_messages / 2)
        return reject(E::event_limit);
    ElicitationResult result{E::none,revision,no_message_index,{}};
    if (events.empty()) return result;
    const auto messages = history.messages();
    const auto records = history.records();
    if (messages.empty()) return reject(E::invalid_event,0);
    try {
        std::vector<std::uint64_t> annotated;
        annotated.reserve(records.size());
        for (const auto & record : records) annotated.push_back(record.source_id);
        std::sort(annotated.begin(), annotated.end());
        result.candidates.reserve(events.size());
        auto last_id = records.empty() ? std::uint64_t{0} : records.back().record_id;
        std::uint64_t previous = 0;
        std::size_t bytes = 0;
        for (std::size_t i = 0; i < events.size(); ++i) {
            const auto & event = events[i];
            const auto prompt = preference_question(event.field);
            if (prompt.empty() || event.question_source == 0 ||
                event.question_source <= previous || event.answer_source <= event.question_source)
                return reject(E::invalid_event,i);
            const auto question = std::lower_bound(messages.begin(),messages.end(),event.question_source,
                [](const Message & m,std::uint64_t id){return m.source_id<id;});
            if (question == messages.end() || question->source_id != event.question_source ||
                question->role != Role::assistant) return reject(E::invalid_event,i);
            const auto answer = question + 1;
            if (answer == messages.end() || answer->source_id != event.answer_source ||
                answer->role != Role::user) return reject(E::invalid_event,i);
            if (question->text.size() > limits.max_text_bytes - bytes) return reject(E::text_limit,i);
            bytes += question->text.size();
            if (answer->text.size() > limits.max_text_bytes - bytes) return reject(E::text_limit,i);
            bytes += answer->text.size();
            if (question->text != prompt) return reject(E::invalid_event,i);
            if (std::binary_search(annotated.begin(),annotated.end(),answer->source_id))
                return reject(E::already_annotated,i);
            std::string_view value = answer->text;
            if (value.ends_with('.')) value.remove_suffix(1);
            std::optional<PreferenceCandidate> candidate;
            if (allowed(event.field,value)) {
                candidate = PreferenceCandidate{{0,answer->source_id,0,answer->text.size(),RecordKind::preference},
                    event.field,P::statement,0,value.size()};
            } else {
                candidate = recognize(*answer,rules);
                if (!candidate) candidate = recognize(*answer,extended_rules);
                if (!candidate || candidate->field != event.field || candidate->form != P::statement)
                    return reject(E::unsupported_answer,i);
            }
            if (last_id == std::numeric_limits<std::uint64_t>::max()) return reject(E::record_id_exhausted,i);
            candidate->record.record_id = ++last_id;
            result.candidates.push_back(*candidate);
            previous = event.answer_source;
        }
    } catch (const std::bad_alloc &) {
        return reject(E::allocation_failure);
    } catch (const std::length_error &) {
        return reject(E::allocation_failure);
    }
    return result;
}
} // namespace sco
