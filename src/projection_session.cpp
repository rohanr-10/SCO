#include "sco/projection_session.hpp"
#include "projection_validation.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace sco {
namespace {
using E = ProjectionSessionError;
constexpr auto counter_max = std::numeric_limits<std::uint64_t>::max();
ProjectionSessionResult failure(E error, ProjectionError planner = ProjectionError::none) noexcept {
    return {error,planner};
}
LocalProjectionPlanResult plan_failure(E error, ProjectionError planner = ProjectionError::none) noexcept {
    return {failure(error,planner),{}};
}
bool valid_binding(std::string_view s) noexcept {
    return !s.empty() && s.size() <= max_projection_binding_bytes;
}
bool bounded_plan(const LocalProjectionPlan & p, ProjectionLimits limits) noexcept {
    return p.lifetime.size() <= max_projection_identity_bytes && valid_binding(p.binding) &&
        p.dispositions.size() <= limits.max_deliveries;
}
std::string checked_lifetime(std::string_view lifetime, ProjectionLimits limits) {
    if (detail::validate_projection_source({lifetime,{},{}},limits).error != ProjectionError::none)
        throw std::invalid_argument("invalid projection session lifetime or limits");
    return std::string(lifetime);
}
} // namespace

ProjectionSession::OwnedField::OwnedField(const ProjectionFieldView & f)
    : source_id(f.source_id), role(f.role), kind(f.kind), payload(f.payload), metadata(f.metadata),
      identity{std::string(f.identity.origin),std::string(f.identity.domain),std::string(f.identity.scope),
               std::string(f.identity.schema),std::string(f.identity.object),std::string(f.identity.version)},
      authorization(f.authorization), repeat_authorized(f.repeat_authorized),
      envelope_omission_safe(f.envelope_omission_safe) {}
ProjectionFieldView ProjectionSession::OwnedField::view(std::string_view lifetime) const noexcept {
    return {source_id,lifetime,role,kind,payload,metadata,
        {identity[0],identity[1],identity[2],identity[3],identity[4],identity[5]},authorization,
        repeat_authorized,envelope_omission_safe};
}
ProjectionSession::ProjectionSession(std::string_view lifetime, ProjectionLimits limits, bool enable_experiment)
    : lifetime_(checked_lifetime(lifetime,limits)), limits_(limits) {
    state_.projection_enabled = enable_experiment;
}
std::optional<ProjectionFieldView> ProjectionSession::source_at(std::size_t index) const noexcept {
    if (index >= source_.size()) return std::nullopt;
    return source_[index].view(lifetime_);
}
ProjectionSessionResult ProjectionSession::admit(std::span<const ProjectionFieldView> batch) noexcept {
    if (state_.phase != ProjectionPhase::ready) return failure(E::wrong_phase);
    if (state_.h == counter_max) return failure(E::exhausted);
    if (batch.empty()) return failure(E::invalid_input);
    if (batch.size() > max_projection_batch || batch.size() > limits_.max_deliveries-source_.size())
        return failure(E::limit);
    const auto previous = source_.empty() ? 0 : source_.back().source_id;
    const auto validation = detail::validate_projection_source({lifetime_,batch,{}},limits_,state_.source_bytes,previous);
    if (validation.error != ProjectionError::none) return failure(E::source_rejected,validation.error);
    // Preserve syntactically valid identity conflicts in the source log;
    // they deny projection at prepare time, not source admission.
    try {
        std::vector<OwnedField> next;
        next.reserve(batch.size());
        for (const auto & field : batch) next.emplace_back(field);
        static_assert(std::is_nothrow_move_constructible_v<OwnedField>);
        batch_ends_.reserve(batch_ends_.size()+1);
        source_.reserve(source_.size()+next.size());
        for (auto & field : next) source_.push_back(std::move(field));
        batch_ends_.push_back(source_.size());
        state_.source_count = source_.size();
        state_.source_bytes = validation.bytes;
        ++state_.h;
        return {};
    } catch (...) { return failure(E::allocation_failure); }
}
LocalProjectionPlanResult ProjectionSession::prepare(std::string_view binding, ProjectionMode mode) const noexcept {
    if (state_.phase != ProjectionPhase::ready) return plan_failure(E::wrong_phase);
    if (state_.h == state_.f || !valid_binding(binding)) return plan_failure(E::invalid_input);
    if (state_.attempt == counter_max || state_.v == counter_max) return plan_failure(E::exhausted);
    if (mode != ProjectionMode::retain_new && mode != ProjectionMode::project_new) return plan_failure(E::invalid_input);
    if (mode == ProjectionMode::project_new && !state_.projection_enabled) return plan_failure(E::disabled);
    try {
        LocalProjectionPlan plan{lifetime_,state_.h,state_.f,state_.v,state_.attempt+1,mode,std::string(binding),{}};
        // A full-visible prefix needs no semantic scan for retain-all. This
        // permits preserving contradictory/expensive input without projecting.
        const bool prior_omission = std::any_of(committed_.begin(),committed_.end(),
            [](const auto & d){return d.witness_source != 0;});
        if (mode == ProjectionMode::retain_new && !prior_omission) {
            plan.dispositions.reserve(source_.size());
            for (const auto & field : source_) plan.dispositions.push_back({field.source_id,0});
        } else {
            std::vector<ProjectionFieldView> views;
            views.reserve(source_.size());
            for (const auto & field : source_) views.push_back(field.view(lifetime_));
            auto result = plan_ingestion_projection({lifetime_,views,committed_,mode == ProjectionMode::project_new},limits_);
            if (!result.ok()) return plan_failure(E::plan_rejected,result.error);
            plan.dispositions = std::move(result.dispositions);
        }
        return {{},std::move(plan)};
    } catch (...) { return plan_failure(E::allocation_failure); }
}
ProjectionSessionResult ProjectionSession::reserve_local(const LocalProjectionPlan & plan) noexcept {
    if (state_.phase != ProjectionPhase::ready) return failure(E::wrong_phase);
    if (!bounded_plan(plan,limits_) || plan.lifetime != lifetime_ || plan.h != state_.h ||
        plan.f != state_.f || plan.v != state_.v || state_.attempt == counter_max ||
        plan.attempt != state_.attempt+1) return failure(E::stale);
    auto expected = prepare(plan.binding,plan.mode);
    if (!expected.ok()) return expected.status;
    if (expected.plan != plan) return failure(E::stale);
    static_assert(std::is_nothrow_move_constructible_v<LocalProjectionPlan>);
    pending_.emplace(std::move(expected.plan));
    state_.attempt = plan.attempt;
    state_.phase = ProjectionPhase::reserved;
    last_.reset();
    return {};
}
bool ProjectionSession::matches_pending(const LocalProjectionPlan & plan) const noexcept {
    return pending_.has_value() && bounded_plan(plan,limits_) && *pending_ == plan;
}
ProjectionSessionResult ProjectionSession::cancel_local(const LocalProjectionPlan & plan) noexcept {
    if (state_.phase != ProjectionPhase::reserved) return failure(E::wrong_phase);
    if (!matches_pending(plan)) return failure(E::stale);
    pending_.reset();
    state_.phase = ProjectionPhase::ready;
    return {};
}
ProjectionSessionResult ProjectionSession::begin_local(const LocalProjectionPlan & plan) noexcept {
    if (state_.phase != ProjectionPhase::reserved) return failure(E::wrong_phase);
    if (!matches_pending(plan)) return failure(E::stale);
    state_.phase = ProjectionPhase::sending;
    return {};
}
ProjectionSessionResult ProjectionSession::uncertain_local(const LocalProjectionPlan & plan) noexcept {
    if (state_.phase != ProjectionPhase::sending && state_.phase != ProjectionPhase::uncertain) return failure(E::wrong_phase);
    if (!matches_pending(plan)) return failure(E::stale);
    state_.phase = ProjectionPhase::uncertain;
    return {};
}
ProjectionSessionResult ProjectionSession::finish_local(const LocalProjectionPlan & plan,
    ProjectionOutcome outcome, std::string_view evidence) noexcept {
    if (!valid_binding(evidence) || (outcome != ProjectionOutcome::accepted && outcome != ProjectionOutcome::not_sent))
        return failure(E::invalid_input);
    if (state_.phase == ProjectionPhase::ready && last_ && bounded_plan(plan,limits_) &&
        last_->plan == plan && last_->outcome == outcome && last_->evidence == evidence) return {};
    if (state_.phase != ProjectionPhase::sending && state_.phase != ProjectionPhase::uncertain) return failure(E::wrong_phase);
    if (!matches_pending(plan)) return failure(E::stale);
    if (outcome == ProjectionOutcome::accepted && state_.v == counter_max) return failure(E::exhausted);
    try {
        // Allocate before mutating state. On failure the unresolved local
        // attempt remains pending; never automatically send or retry it.
        std::string saved(evidence);
        std::vector<ProjectionDisposition> next;
        if (outcome == ProjectionOutcome::accepted) next = pending_->dispositions;
        static_assert(std::is_nothrow_move_constructible_v<LastReceipt>);
        last_.emplace(LastReceipt{std::move(*pending_),outcome,std::move(saved)});
        pending_.reset();
        if (outcome == ProjectionOutcome::accepted) {
            committed_.swap(next);
            state_.committed_count = committed_.size();
            state_.f = state_.h;
            ++state_.v;
        }
        state_.phase = ProjectionPhase::ready;
        return {};
    } catch (...) { return failure(E::allocation_failure); }
}
void ProjectionSession::invalidate() noexcept {
    state_.phase = ProjectionPhase::blocked;
    state_.projection_enabled = false;
    last_.reset();
    if (state_.attempt != counter_max) ++state_.attempt;
}
ProjectionSessionResult ProjectionSession::recover_local(const LocalProjectionRebuild & proof) noexcept {
    if (state_.phase != ProjectionPhase::blocked && state_.phase != ProjectionPhase::uncertain) return failure(E::wrong_phase);
    if (state_.attempt == counter_max || state_.v == counter_max) return failure(E::exhausted);
    if (proof.lifetime.size() > max_projection_identity_bytes || proof.lifetime != lifetime_ ||
        proof.h != state_.h || proof.f != state_.f || proof.v != state_.v || proof.attempt != state_.attempt ||
        !proof.fenced || !proof.full_confirmed || !valid_binding(proof.operation) || !valid_binding(proof.evidence))
        return failure(E::stale);
    try {
        std::vector<ProjectionDisposition> next;
        next.reserve(source_.size());
        for (const auto & field : source_) next.push_back({field.source_id,0});
        committed_.swap(next);
        pending_.reset();
        last_.reset();
        state_.committed_count = committed_.size();
        state_.f = state_.h;
        ++state_.v;
        ++state_.attempt;
        state_.phase = ProjectionPhase::ready;
        // Recovery is abstract; do not re-enable historical authorizations.
        state_.projection_enabled = false;
        return {};
    } catch (...) { return failure(E::allocation_failure); }
}
} // namespace sco
