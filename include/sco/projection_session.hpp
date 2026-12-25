#pragma once

#include "sco/projection.hpp"
#include <optional>

namespace sco {

// Experimental local state machine. No operation sends a request, attests a
// cache, authorizes a live dispatch or promises crash/remote exactly-once.
// The caller must serialize ALL access and own lifetime identity and trust.
inline constexpr std::size_t max_projection_batch = 256;
inline constexpr std::size_t max_projection_binding_bytes = 4096;
enum class ProjectionPhase : std::uint8_t { ready, reserved, sending, uncertain, blocked };
enum class ProjectionMode : std::uint8_t { retain_new, project_new };
enum class ProjectionOutcome : std::uint8_t { accepted, not_sent };
enum class ProjectionSessionError : std::uint8_t {
    none, wrong_phase, invalid_input, exhausted, limit, disabled, source_rejected,
    plan_rejected, stale, allocation_failure
};
struct ProjectionSessionResult {
    ProjectionSessionError error = ProjectionSessionError::none;
    ProjectionError planner_error = ProjectionError::none;
    [[nodiscard]] bool ok() const noexcept { return error == ProjectionSessionError::none; }
};
struct ProjectionSessionState {
    std::uint64_t h = 0, f = 0, v = 0, attempt = 0;
    ProjectionPhase phase = ProjectionPhase::ready;
    std::size_t source_count = 0, committed_count = 0, source_bytes = 0;
    bool projection_enabled = false;
    bool operator==(const ProjectionSessionState &) const = default;
};
struct LocalProjectionPlan {
    std::string lifetime;
    std::uint64_t h = 0, f = 0, v = 0, attempt = 0;
    ProjectionMode mode = ProjectionMode::retain_new;
    // Opaque exact TEST binding; not rendered request bytes or an attestation.
    std::string binding;
    std::vector<ProjectionDisposition> dispositions;
    bool operator==(const LocalProjectionPlan &) const = default;
};
struct LocalProjectionPlanResult {
    ProjectionSessionResult status;
    LocalProjectionPlan plan;
    [[nodiscard]] bool ok() const noexcept { return status.ok(); }
};
struct LocalProjectionRebuild {
    std::string_view lifetime;
    std::uint64_t h = 0, f = 0, v = 0, attempt = 0;
    std::string_view operation, evidence;
    bool fenced = false, full_confirmed = false;
};

class ProjectionSession final {
public:
    // Invalid lifetime/limits throw invalid_argument. Allocation can throw.
    // enable_experiment permits structural projected *local simulation* only.
    explicit ProjectionSession(std::string_view lifetime, ProjectionLimits limits = {},
                               bool enable_experiment = false);
    ~ProjectionSession() = default;
    ProjectionSession(const ProjectionSession &) = delete;
    ProjectionSession & operator=(const ProjectionSession &) = delete;
    ProjectionSession(ProjectionSession &&) = delete;
    ProjectionSession & operator=(ProjectionSession &&) = delete;

    [[nodiscard]] ProjectionSessionState state() const noexcept { return state_; }
    // Borrowed read-only views: reacquire after any mutating call (including
    // rejection) or destruction. Source payloads are opaque bytes, not C strings.
    [[nodiscard]] std::optional<ProjectionFieldView> source_at(std::size_t index) const noexcept;
    [[nodiscard]] std::span<const std::size_t> batch_ends() const noexcept { return batch_ends_; }
    [[nodiscard]] std::span<const ProjectionDisposition> committed() const noexcept { return committed_; }
    [[nodiscard]] ProjectionSessionResult admit(std::span<const ProjectionFieldView> batch) noexcept;
    [[nodiscard]] LocalProjectionPlanResult prepare(std::string_view binding,
        ProjectionMode mode = ProjectionMode::retain_new) const noexcept;
    [[nodiscard]] ProjectionSessionResult reserve_local(const LocalProjectionPlan & plan) noexcept;
    [[nodiscard]] ProjectionSessionResult cancel_local(const LocalProjectionPlan & plan) noexcept;
    [[nodiscard]] ProjectionSessionResult begin_local(const LocalProjectionPlan & plan) noexcept;
    [[nodiscard]] ProjectionSessionResult uncertain_local(const LocalProjectionPlan & plan) noexcept;
    [[nodiscard]] ProjectionSessionResult finish_local(const LocalProjectionPlan & plan,
        ProjectionOutcome outcome, std::string_view evidence) noexcept;
    // All invalidations permanently disable new projection for this lifetime;
    // immutable historical authorization flags must never be revived by rebuild.
    void invalidate() noexcept;
    [[nodiscard]] ProjectionSessionResult recover_local(const LocalProjectionRebuild & proof) noexcept;

private:
    struct OwnedField {
        std::uint64_t source_id;
        Role role;
        ProjectionFieldKind kind;
        std::string payload, metadata;
        std::array<std::string,6> identity;
        std::string authorization;
        bool repeat_authorized, envelope_omission_safe;
        explicit OwnedField(const ProjectionFieldView & field);
        [[nodiscard]] ProjectionFieldView view(std::string_view lifetime) const noexcept;
    };
    struct LastReceipt {
        LocalProjectionPlan plan;
        ProjectionOutcome outcome;
        std::string evidence;
    };
    [[nodiscard]] bool matches_pending(const LocalProjectionPlan & plan) const noexcept;
    std::string lifetime_;
    ProjectionLimits limits_;
    ProjectionSessionState state_;
    std::vector<OwnedField> source_;
    std::vector<std::size_t> batch_ends_;
    std::vector<ProjectionDisposition> committed_;
    std::optional<LocalProjectionPlan> pending_;
    std::optional<LastReceipt> last_;
};
} // namespace sco
