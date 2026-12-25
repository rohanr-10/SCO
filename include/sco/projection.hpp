#pragma once

#include "sco/context.hpp"
#include <array>

namespace sco {

// Experimental D4a: one logical field per source delivery. Not a renderer,
// authenticator, session owner, or dispatch authorization API.
enum class ProjectionFieldKind : std::uint8_t { protected_field, immutable_snapshot };
struct SnapshotIdentityView {
    std::string_view origin, domain, scope, schema, object, version;
};
struct ProjectionFieldView {
    std::uint64_t source_id = 0;
    std::string_view lifetime;
    Role role = Role::user;
    ProjectionFieldKind kind = ProjectionFieldKind::protected_field;
    std::string_view payload;
    // Host-supplied complete semantically relevant metadata, byte exact.
    std::string_view metadata;
    SnapshotIdentityView identity{};
    // Host-supplied active authorization binding; not an authentication token.
    std::string_view authorization;
    bool repeat_authorized = false;
    bool envelope_omission_safe = false;
};
struct ProjectionDisposition {
    std::uint64_t source_id = 0;
    std::uint64_t witness_source = 0; // zero = retain; otherwise direct earlier retained witness
    bool operator==(const ProjectionDisposition &) const = default;
};
inline constexpr std::size_t max_projection_deliveries = 4096;
inline constexpr std::size_t max_projection_source_bytes = 16U * 1024U * 1024U;
inline constexpr std::size_t max_projection_field_bytes = 4U * 1024U * 1024U;
inline constexpr std::size_t max_projection_identity_bytes = 256;
inline constexpr std::size_t max_projection_metadata_bytes = 4096;
inline constexpr std::size_t max_projection_comparison_bytes = 64U * 1024U * 1024U;
struct ProjectionLimits {
    std::size_t max_deliveries = max_projection_deliveries;
    std::size_t max_source_bytes = max_projection_source_bytes;
    std::size_t max_comparison_bytes = max_projection_comparison_bytes;
};
struct ProjectionRequest {
    std::string_view lifetime;
    std::span<const ProjectionFieldView> source;
    // Host asserts this is the actually visible committed prefix. Kernel
    // verifies structural coverage and witnesses, not actual model visibility.
    std::span<const ProjectionDisposition> committed_prefix;
    bool enabled = false; // no new omissions by default; not a rebuild operation
};
enum class ProjectionError : std::uint8_t {
    none, invalid_limits, invalid_lifetime, invalid_field, source_limit,
    invalid_prefix, identity_conflict, comparison_limit, allocation_failure
};
struct ProjectionResult {
    ProjectionError error = ProjectionError::none;
    std::vector<ProjectionDisposition> dispositions;
    std::size_t new_omissions = 0;
    std::size_t comparison_units = 0;
    [[nodiscard]] bool ok() const noexcept { return error == ProjectionError::none; }
};

// Pure bounded structural candidate planner. Borrowed inputs must remain
// immutable throughout the call. No source bytes are copied or modified.
// Rejection returns no dispositions; caller must not treat it as an empty
// request or silently discard source. This result never authorizes inference.
[[nodiscard]] ProjectionResult plan_ingestion_projection(const ProjectionRequest & request,
                                                         ProjectionLimits limits = {}) noexcept;
} // namespace sco
