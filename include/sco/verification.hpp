#pragma once

#include "sco/compiler.hpp"

namespace sco {

// The trusted adapter evaluates the exact supplied sequences for the current
// task and model. A positive result is an adapter assertion, not a proof of
// unrestricted semantic equivalence. Zero/false defaults deny forwarding.
struct CandidateAssessment {
    bool task_approved = false;
    bool templates_valid = false;
    bool cache_policy_approved = false;
    std::size_t original_tokens = 0;
    std::size_t candidate_tokens = 0;
};

using AssessCandidate = CandidateAssessment (*)(std::span<const Message> original,
    std::span<const Message> candidate, void * user_data);

enum class ForwardDecision : std::uint8_t { use_original, use_candidate };
enum class VerificationReason : std::uint8_t {
    not_enabled, invalid_original, compilation_failed, candidate_mismatch,
    no_reduction, missing_assessor, assessment_failed, task_not_approved,
    invalid_template, cache_not_approved, invalid_token_counts,
    no_token_savings, approved
};

struct VerificationResult {
    ForwardDecision decision = ForwardDecision::use_original;
    VerificationReason reason = VerificationReason::not_enabled;
    // Populated only on approval. On fallback forward the caller's untouched
    // original request, never this empty vector.
    std::vector<Message> messages;
    std::vector<OmissionEvidence> omissions;
    CandidateAssessment assessment{};
};

// Opt-in gate. Host retains the full original request and asserts that the
// supplied views losslessly represent it. Request spans and candidate must be
// bound to this exact History instance. No input/history mutation, including
// via the assessor, is permitted for the duration of the call. The assessor
// is synchronous and trusted: it must render/count both exact sequences using
// the same model, template and generation options, and enforce task/policy
// applicability and cache constraints. A callback must not retain spans.
// This gate cannot verify an assessor's honesty or bound its execution time.
[[nodiscard]] VerificationResult verify_candidate(const History & history,
    std::span<const MessageView> original, const CompileRequest & request,
    const CompileResult & candidate, CompilerLimits limits = {},
    AssessCandidate assessor = nullptr, void * user_data = nullptr,
    bool enabled = false) noexcept;

} // namespace sco
