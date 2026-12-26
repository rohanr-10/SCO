#include "sco/projection_gate.hpp"
#include <algorithm>

namespace sco {
namespace {
using R = ProjectionGateReason;
ProjectionGateResult reject(R reason) noexcept { return {reason,{},0}; }
// Independent exact-field comparison, not the planner's equality helper.
// Owned field lengths are bounded; string_view equality checks length before
// reading contents. No scanning of unbounded external strings is necessary.
bool same_identity(const SnapshotIdentityView & a, const SnapshotIdentityView & b) noexcept {
    return a.origin==b.origin && a.domain==b.domain && a.scope==b.scope &&
        a.schema==b.schema && a.object==b.object && a.version==b.version;
}
bool same_field(const ProjectionFieldView & a, const ProjectionFieldView & b) noexcept {
    return a.source_id==b.source_id && a.lifetime==b.lifetime && a.role==b.role &&
        a.kind==b.kind && a.payload==b.payload && a.metadata==b.metadata &&
        same_identity(a.identity,b.identity) && a.authorization==b.authorization &&
        a.repeat_authorized==b.repeat_authorized && a.envelope_omission_safe==b.envelope_omission_safe;
}
bool eligible(const ProjectionFieldView & f) noexcept {
    return f.kind==ProjectionFieldKind::immutable_snapshot && f.repeat_authorized &&
        f.envelope_omission_safe && !f.authorization.empty();
}
} // namespace
ProjectionGateResult assess_projection_evidence(const ProjectionSession & session,
    const LocalProjectionPlan & candidate, const ProjectionGateRequest & request,
    CacheWorkLimits limits) noexcept {
    if (!request.enabled) return reject(R::disabled);
    const auto state=session.state();
    if (state.phase!=ProjectionPhase::ready || !state.projection_enabled ||
        candidate.mode!=ProjectionMode::project_new || candidate.lifetime.empty() ||
        candidate.lifetime.size()>max_projection_identity_bytes || candidate.binding.empty() ||
        candidate.binding.size()>max_projection_binding_bytes ||
        candidate.dispositions.size()!=state.source_count || candidate.h!=state.h ||
        candidate.f!=state.f || candidate.v!=state.v) return reject(R::stale_or_rejected_plan);
    if (request.original.binding!=candidate.binding || request.candidate.binding!=candidate.binding ||
        request.original.fields.size()>state.source_count || request.candidate.fields.size()>state.source_count ||
        request.active_witnesses.size()>state.source_count) return reject(R::invalid_evidence);
    // Replay against owned data, then independently verify the partition and
    // witness edges. prepare handles allocation failure and attempt exhaustion.
    const auto projected=session.prepare(candidate.binding,ProjectionMode::project_new);
    if (!projected.ok() || projected.plan!=candidate) return reject(R::stale_or_rejected_plan);
    const auto original=session.prepare(candidate.binding,ProjectionMode::retain_new);
    if (!original.ok() || original.plan.dispositions.size()!=state.source_count)
        return reject(R::stale_or_rejected_plan);
    const auto committed=session.committed();
    if (committed.size()!=state.committed_count || committed.size()>state.source_count)
        return reject(R::stale_or_rejected_plan);
    std::size_t oi=0, ci=0, ai=0, omitted=0;
    for (std::size_t i=0;i<state.source_count;++i) {
        const auto field=session.source_at(i);
        if (!field) return reject(R::manifest_mismatch);
        const auto & od=original.plan.dispositions[i];
        const auto & cd=candidate.dispositions[i];
        if (od.source_id!=field->source_id || cd.source_id!=field->source_id ||
            (i<committed.size() && (od!=committed[i] || cd!=committed[i])) ||
            (i>=committed.size() && od.witness_source!=0)) return reject(R::manifest_mismatch);
        if (od.witness_source==0) {
            if (oi==request.original.fields.size() || !same_field(*field,request.original.fields[oi]))
                return reject(R::manifest_mismatch);
            ++oi;
        }
        if (cd.witness_source==0) {
            if (ci==request.candidate.fields.size() || !same_field(*field,request.candidate.fields[ci]))
                return reject(R::manifest_mismatch);
            ++ci;
            continue;
        }
        if (!eligible(*field) || ai==request.active_witnesses.size()) return reject(R::witness_mismatch);
        const auto & active=request.active_witnesses[ai++];
        if (active.source_id!=cd.source_id || active.witness_source!=cd.witness_source ||
            active.authorization!=field->authorization || cd.witness_source>=cd.source_id)
            return reject(R::witness_mismatch);
        const auto end=candidate.dispositions.begin()+static_cast<std::ptrdiff_t>(i);
        const auto it=std::lower_bound(candidate.dispositions.begin(),end,cd.witness_source,
            [](const ProjectionDisposition & d,std::uint64_t id){return d.source_id<id;});
        if (it==end || it->source_id!=cd.witness_source || it->witness_source!=0)
            return reject(R::witness_mismatch);
        const auto witness=session.source_at(static_cast<std::size_t>(it-candidate.dispositions.begin()));
        if (!witness || !eligible(*witness) || witness->lifetime!=field->lifetime ||
            witness->role!=field->role || !same_identity(witness->identity,field->identity) ||
            witness->metadata!=field->metadata || witness->payload!=field->payload ||
            witness->authorization!=field->authorization) return reject(R::witness_mismatch);
        if (i>=committed.size()) ++omitted;
    }
    if (oi!=request.original.fields.size() || ci!=request.candidate.fields.size())
        return reject(R::manifest_mismatch);
    if (ai!=request.active_witnesses.size()) return reject(R::witness_mismatch);
    if (omitted==0) return reject(R::no_new_omission);
    const auto work=assess_cache_work({request.original.tokens,request.candidate.tokens,
        request.resident,request.cache_mode,true},limits);
    if (!work.permits_candidate()) return {R::cache_rejected,work,0};
    if (work.candidate_reused<work.original_reused) return {R::prefix_regression,work,0};
    return {R::conditional_candidate,work,omitted};
}
} // namespace sco
