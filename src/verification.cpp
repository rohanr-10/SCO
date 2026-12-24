#include "sco/verification.hpp"

#include <algorithm>
#include <utility>

namespace sco {
namespace {
VerificationResult fallback(VerificationReason reason) noexcept {
    VerificationResult result;
    result.reason = reason;
    return result;
}

bool matches_original(std::span<const Message> history,
                      std::span<const MessageView> original) noexcept {
    if (history.size() != original.size()) return false;
    for (std::size_t i = 0; i < history.size(); ++i) {
        const auto & a = history[i];
        const auto & b = original[i];
        if (b.kind != MessageKind::plain_text || a.source_id != b.source_id ||
            a.role != b.role || a.text != b.text) return false;
    }
    return true;
}

bool matches_candidate(const CompileResult & a, const CompileResult & b) noexcept {
    return a.status == b.status && a.error == b.error &&
        a.resolution_error == b.resolution_error && a.revision == b.revision &&
        a.error_index == b.error_index && a.original_text_bytes == b.original_text_bytes &&
        a.candidate_text_bytes == b.candidate_text_bytes && a.messages == b.messages &&
        a.omissions == b.omissions;
}

// Independent structural check: the output and omission evidence must form
// an ordered, disjoint, exhaustive partition of the original source IDs.
// Check bytes, roles, chronology and evidence endpoints, independently of
// the compiler's slot-resolution machinery.
bool valid_partition(const History & history, const CompileRequest & request,
                     const CompilerLimits & limits, const CompileResult & candidate) noexcept {
    const auto source = history.messages();
    const auto records = history.records();
    for (std::size_t i = 1; i < candidate.messages.size(); ++i) {
        if (candidate.messages[i-1].source_id >= candidate.messages[i].source_id) return false;
    }
    const auto retained = [&](std::uint64_t id) noexcept {
        const auto it = std::lower_bound(candidate.messages.begin(), candidate.messages.end(), id,
            [](const Message & m, std::uint64_t key) { return m.source_id < key; });
        return it != candidate.messages.end() && it->source_id == id;
    };
    const auto record = [&](std::uint64_t id) noexcept -> const SemanticRecord * {
        const auto it = std::lower_bound(records.begin(), records.end(), id,
            [](const SemanticRecord & r, std::uint64_t key) { return r.record_id < key; });
        return it != records.end() && it->record_id == id ? &*it : nullptr;
    };
    const auto tail = source.size() - std::min(source.size(), limits.preserve_tail);
    std::uint64_t last_user = 0;
    for (auto it = source.rbegin(); it != source.rend(); ++it) {
        if (it->role == Role::user) { last_user = it->source_id; break; }
    }
    std::size_t position = 0;
    std::size_t kept = 0, omitted = 0, original_bytes = 0, candidate_bytes = 0;
    for (const auto & message : source) {
        original_bytes += message.text.size();
        if (kept < candidate.messages.size() && candidate.messages[kept].source_id == message.source_id) {
            if (candidate.messages[kept] != message) return false;
            candidate_bytes += message.text.size();
            ++kept;
        } else {
            if (omitted == candidate.omissions.size()) return false;
            const auto & evidence = candidate.omissions[omitted++];
            if (message.role != Role::user || position >= tail || message.source_id == last_user ||
                evidence.omitted_source != message.source_id || evidence.retained_source <= message.source_id) return false;
            const auto witness = std::lower_bound(candidate.messages.begin(), candidate.messages.end(),
                evidence.retained_source, [](const Message & m, std::uint64_t id) { return m.source_id < id; });
            if (witness == candidate.messages.end() || witness->source_id != evidence.retained_source ||
                witness->role != Role::user) return false;
            const auto * a = record(evidence.grant.omit_record);
            const auto * b = record(evidence.grant.witness_record);
            if (!a || !b || a->source_id != message.source_id || b->source_id != witness->source_id ||
                a->begin != 0 || b->begin != 0 || a->end != message.text.size() || b->end != witness->text.size() ||
                a->kind != b->kind || (a->kind != RecordKind::fact && a->kind != RecordKind::preference)) return false;
            if (evidence.grant.reason == OmissionReason::exact_active_repeat) {
                if (message.text != witness->text) return false;
            } else if (evidence.grant.reason != OmissionReason::explicit_replacement) return false;
        }
        ++position;
    }
    for (const auto id : request.protected_sources) if (!retained(id)) return false;
    for (const auto & d : request.dependencies) if (!retained(d.required_source)) return false;
    return kept == candidate.messages.size() && omitted == candidate.omissions.size() &&
        original_bytes == candidate.original_text_bytes && candidate_bytes == candidate.candidate_text_bytes;
}
} // namespace

VerificationResult verify_candidate(const History & history,
    std::span<const MessageView> original, const CompileRequest & request,
    const CompileResult & candidate, CompilerLimits limits,
    AssessCandidate assessor, void * user_data, bool enabled) noexcept {
    if (!enabled) return fallback(VerificationReason::not_enabled);
    if (!history.valid_configuration() || !matches_original(history.messages(), original)) {
        return fallback(VerificationReason::invalid_original);
    }
    // Never rely on a candidate's caller-controlled status, counters, or
    // omission evidence. Rebuild from trusted request and immutable history.
    auto expected = compile_context(history, request, limits);
    if (!expected.ok()) return fallback(VerificationReason::compilation_failed);
    if (!matches_candidate(expected, candidate) || !valid_partition(history, request, limits, expected)) {
        return fallback(VerificationReason::candidate_mismatch);
    }
    if (expected.status != CompileStatus::candidate || expected.omissions.empty()) {
        return fallback(VerificationReason::no_reduction);
    }
    if (!assessor) return fallback(VerificationReason::missing_assessor);
    CandidateAssessment assessment;
    try {
        assessment = assessor(history.messages(), expected.messages, user_data);
    } catch (...) {
        return fallback(VerificationReason::assessment_failed);
    }
    if (!assessment.task_approved) return fallback(VerificationReason::task_not_approved);
    if (!assessment.templates_valid) return fallback(VerificationReason::invalid_template);
    if (!assessment.cache_policy_approved) return fallback(VerificationReason::cache_not_approved);
    if (!assessment.original_tokens || !assessment.candidate_tokens) {
        return fallback(VerificationReason::invalid_token_counts);
    }
    if (assessment.candidate_tokens >= assessment.original_tokens) {
        return fallback(VerificationReason::no_token_savings);
    }
    VerificationResult result;
    result.decision = ForwardDecision::use_candidate;
    result.reason = VerificationReason::approved;
    result.assessment = assessment;
    result.messages = std::move(expected.messages);
    result.omissions = std::move(expected.omissions);
    return result;
}
} // namespace sco
