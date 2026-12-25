#pragma once
#include "sco/projection.hpp"

namespace sco::detail {
// Internal shared validation, with no allocations and no semantic conflict scan.
struct ProjectionValidation {
    ProjectionError error;
    std::size_t bytes;
    std::size_t comparison_units;
};
[[nodiscard]] ProjectionValidation validate_projection_source(
    const ProjectionRequest & request, ProjectionLimits limits,
    std::size_t initial_bytes = 0, std::uint64_t previous_id = 0) noexcept;
}
