#include "sco/projection.hpp"
#include "projection_validation.hpp"
#include <algorithm>

namespace sco {
namespace {
using Components = std::array<std::string_view,6>;
Components components(const SnapshotIdentityView & id) noexcept {
    return {id.origin,id.domain,id.scope,id.schema,id.object,id.version};
}
ProjectionResult reject(ProjectionError error) noexcept {
    ProjectionResult result;
    result.error = error;
    return result;
}
bool valid_role(Role role) noexcept {
    switch (role) {
        case Role::system: case Role::developer: case Role::user:
        case Role::assistant: case Role::tool: return true;
    }
    return false;
}
bool add_bounded(std::size_t & total, std::size_t amount, std::size_t cap) noexcept {
    if (amount > cap - total) return false;
    total += amount;
    return true;
}
struct Budget {
    std::size_t cap;
    std::size_t used = 0;
    bool exhausted = false;
    bool charge(std::size_t units) noexcept {
        if (exhausted || !add_bounded(used,units,cap)) {
            exhausted = true;
            return false;
        }
        return true;
    }
    bool equal(std::string_view a, std::string_view b) noexcept {
        // Charge a conservative upper bound, including length checks, even
        // when equality could short-circuit. All lengths validated first.
        return charge(1 + std::max(a.size(),b.size())) && a == b;
    }
};
bool same_identity(const ProjectionFieldView & a, const ProjectionFieldView & b,
                   Budget & budget) noexcept {
    const auto x = components(a.identity), y = components(b.identity);
    for (std::size_t i=0;i<x.size();++i) if (!budget.equal(x[i],y[i])) return false;
    return true;
}
bool eligible(const ProjectionFieldView & field) noexcept {
    return field.repeat_authorized && field.envelope_omission_safe;
}
} // namespace

detail::ProjectionValidation detail::validate_projection_source(
    const ProjectionRequest & request, ProjectionLimits limits,
    std::size_t initial_bytes, std::uint64_t previous_id) noexcept {
    const auto invalid = [](ProjectionError error) noexcept {
        return ProjectionValidation{error,0,0};
    };
    if (limits.max_deliveries == 0 || limits.max_deliveries > max_projection_deliveries ||
        limits.max_source_bytes == 0 || limits.max_source_bytes > max_projection_source_bytes ||
        limits.max_comparison_bytes == 0 || limits.max_comparison_bytes > max_projection_comparison_bytes)
        return invalid(ProjectionError::invalid_limits);
    if (request.lifetime.empty() || request.lifetime.size() > max_projection_identity_bytes)
        return invalid(ProjectionError::invalid_lifetime);
    if (request.source.size() > limits.max_deliveries) return invalid(ProjectionError::source_limit);
    if (request.committed_prefix.size() > request.source.size()) return invalid(ProjectionError::invalid_prefix);
    Budget budget{limits.max_comparison_bytes};
    if (initial_bytes > limits.max_source_bytes) return invalid(ProjectionError::source_limit);
    std::size_t total = initial_bytes;
    std::uint64_t last = previous_id;
    for (const auto & field : request.source) {
        if (field.source_id <= last || !valid_role(field.role) ||
            field.lifetime.empty() || field.lifetime.size() > max_projection_identity_bytes ||
            field.payload.size() > max_projection_field_bytes ||
            field.metadata.size() > max_projection_metadata_bytes ||
            field.authorization.size() > max_projection_metadata_bytes)
            return invalid(ProjectionError::invalid_field);
        if (!budget.equal(field.lifetime,request.lifetime))
            return invalid(budget.exhausted ? ProjectionError::comparison_limit : ProjectionError::invalid_lifetime);
        last = field.source_id;
        std::size_t metadata = 0;
        if (!add_bounded(metadata,field.lifetime.size(),max_projection_metadata_bytes) ||
            !add_bounded(metadata,field.metadata.size(),max_projection_metadata_bytes) ||
            !add_bounded(metadata,field.authorization.size(),max_projection_metadata_bytes))
            return invalid(ProjectionError::source_limit);
        const auto id = components(field.identity);
        if (field.kind == ProjectionFieldKind::immutable_snapshot) {
            // This first adapter contract only allows host-owned inert fields
            // within user/developer envelopes. Other roles remain protected.
            if ((field.role != Role::user && field.role != Role::developer) ||
                (field.repeat_authorized && field.authorization.empty()))
                return invalid(ProjectionError::invalid_field);
            for (const auto value : id) {
                if (value.empty() || value.size() > max_projection_identity_bytes)
                    return invalid(ProjectionError::invalid_field);
                if (!add_bounded(metadata,value.size(),max_projection_metadata_bytes))
                    return invalid(ProjectionError::source_limit);
            }
        } else if (field.kind == ProjectionFieldKind::protected_field) {
            if (field.repeat_authorized || field.envelope_omission_safe || !field.authorization.empty() ||
                std::any_of(id.begin(),id.end(),[](std::string_view v){return !v.empty();}))
                return invalid(ProjectionError::invalid_field);
        } else return invalid(ProjectionError::invalid_field);
        if (!add_bounded(total,metadata,limits.max_source_bytes) ||
            !add_bounded(total,field.payload.size(),limits.max_source_bytes))
            return invalid(ProjectionError::source_limit);
    }
    return {ProjectionError::none,total,budget.used};
}

ProjectionResult plan_ingestion_projection(const ProjectionRequest & request, ProjectionLimits limits) noexcept {
    const auto validation = detail::validate_projection_source(request,limits);
    if (validation.error != ProjectionError::none) return reject(validation.error);
    Budget budget{limits.max_comparison_bytes,validation.comparison_units};
    try {
        ProjectionResult result;
        result.dispositions.reserve(request.source.size());
        for (std::size_t i=0;i<request.source.size();++i) {
            const auto & field = request.source[i];
            const bool committed = i < request.committed_prefix.size();
            const auto prior = committed ? request.committed_prefix[i] : ProjectionDisposition{field.source_id,0};
            if (prior.source_id != field.source_id || prior.witness_source >= field.source_id)
                return reject(ProjectionError::invalid_prefix);
            std::uint64_t witness = 0;
            bool prior_verified = prior.witness_source == 0;
            if (field.kind == ProjectionFieldKind::immutable_snapshot) {
                for (std::size_t j=0;j<i;++j) {
                    if (!budget.charge(1)) return reject(ProjectionError::comparison_limit);
                    const auto & earlier = request.source[j];
                    if (earlier.kind != ProjectionFieldKind::immutable_snapshot) continue;
                    const bool same = same_identity(field,earlier,budget);
                    if (budget.exhausted) return reject(ProjectionError::comparison_limit);
                    if (!same) continue;
                    // Check all matching identities, including omitted and
                    // unauthorized deliveries. Never hide version collisions.
                    const bool value_equal = field.role == earlier.role &&
                        budget.equal(field.metadata,earlier.metadata) && budget.equal(field.payload,earlier.payload);
                    if (budget.exhausted) return reject(ProjectionError::comparison_limit);
                    if (!value_equal) return reject(ProjectionError::identity_conflict);
                    if (!eligible(field) || !eligible(earlier) || result.dispositions[j].witness_source != 0) continue;
                    const bool auth_equal = budget.equal(field.authorization,earlier.authorization);
                    if (budget.exhausted) return reject(ProjectionError::comparison_limit);
                    if (!auth_equal) continue;
                    if (witness == 0) witness = earlier.source_id;
                    if (prior.witness_source == earlier.source_id) prior_verified = true;
                }
            }
            if (committed) {
                if (!prior_verified) return reject(ProjectionError::invalid_prefix);
                result.dispositions.push_back(prior);
            } else {
                const auto selected = request.enabled ? witness : 0;
                result.dispositions.push_back({field.source_id,selected});
                if (selected != 0) ++result.new_omissions;
            }
        }
        result.comparison_units = budget.used;
        return result;
    } catch (...) {
        return reject(ProjectionError::allocation_failure);
    }
}
} // namespace sco
