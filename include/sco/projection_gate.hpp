#pragma once

#include "sco/projection_session.hpp"
#include "sco/cache_policy.hpp"

namespace sco {
// Experimental evidence gate. All evidence is borrowed and must be immutable
// during the call. Caller serializes access to session. No live authority:
// the typed manifest is not proof of a real renderer, tokenizer or cache.
struct ProjectionRenderEvidence {
    std::string_view binding; // exact common configuration/authorization epoch
    std::span<const ProjectionFieldView> fields; // actual adapter input manifest
    std::span<const std::int32_t> tokens; // host-reported rendering of that manifest
};
struct ProjectionActiveWitness {
    std::uint64_t source_id = 0, witness_source = 0;
    std::string_view authorization; // host-confirmed current contract, not a credential
};
struct ProjectionGateRequest {
    ProjectionRenderEvidence original, candidate;
    std::span<const ProjectionActiveWitness> active_witnesses; // source order, ALL omissions
    std::span<const std::int32_t> resident;
    CacheWorkMode cache_mode = CacheWorkMode::unknown;
    bool enabled = false;
};
enum class ProjectionGateReason : std::uint8_t {
    disabled, stale_or_rejected_plan, invalid_evidence, manifest_mismatch,
    witness_mismatch, no_new_omission, cache_rejected, prefix_regression,
    conditional_candidate
};
struct ProjectionGateResult {
    ProjectionGateReason reason = ProjectionGateReason::disabled;
    CacheWorkResult work;
    std::size_t new_omissions = 0;
    [[nodiscard]] bool conditional_candidate() const noexcept {
        return reason == ProjectionGateReason::conditional_candidate;
    }
};
// Verifies the full typed manifests against owned source, the committed
// prefix and the deterministic plans. Requires fresh host assertions for
// every historical and new omission. Compares token-work proxy and requires
// no reduction of reusable prefix. Never reserves, mutates or dispatches.
// A positive result is conditional on the host's truthful evidence; not a
// semantic-equivalence, rendering, cache-residency or receipt attestation.
[[nodiscard]] ProjectionGateResult assess_projection_evidence(
    const ProjectionSession & session, const LocalProjectionPlan & candidate,
    const ProjectionGateRequest & request, CacheWorkLimits limits = {}) noexcept;
} // namespace sco
