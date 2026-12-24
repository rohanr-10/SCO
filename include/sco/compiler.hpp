#pragma once

#include "sco/resolution.hpp"

namespace sco {

enum class OmissionReason : std::uint8_t { exact_active_repeat, explicit_replacement };

// Trusted host authorization for a single whole-message omission. Neither a
// semantic record nor a resolution result alone authorizes omission.
struct OmissionGrant {
    std::uint64_t omit_record = 0;
    std::uint64_t witness_record = 0;
    OmissionReason reason = OmissionReason::exact_active_repeat;
    bool operator==(const OmissionGrant &) const = default;
};

struct SourceDependency {
    std::uint64_t dependent_source = 0;
    std::uint64_t required_source = 0;
};

struct CompilerLimits {
    ResolutionLimits resolution{};
    std::size_t max_grants = 4'096;
    std::size_t max_dependencies = 16'384;
    // The last user message is protected independently of this suffix.
    std::size_t preserve_tail = 4;
};

// Bind this request to the exact originating History and revision. The host
// must explicitly authorize every omission and supply known dependencies.
// Never derive grants directly from untrusted conversation text.
struct CompileRequest {
    std::uint64_t expected_revision = 0;
    std::span<const SlotDeclaration> declarations{};
    std::span<const OmissionGrant> grants{};
    std::span<const SourceDependency> dependencies{};
    std::span<const std::uint64_t> protected_sources{};
};

enum class CompileStatus : std::uint8_t { rejected, unchanged, candidate };
enum class CompileError : std::uint8_t {
    none, invalid_limits, invalid_history, stale_revision, request_limit,
    invalid_dependency, invalid_protection, resolution_failure,
    invalid_grant, protected_source, duplicate_omission, omitted_witness,
    allocation_failure
};

struct OmissionEvidence {
    std::uint64_t omitted_source;
    std::uint64_t retained_source;
    OmissionGrant grant;
    bool operator==(const OmissionEvidence &) const = default;
};

struct CompileResult {
    CompileStatus status = CompileStatus::rejected;
    CompileError error = CompileError::none;
    ResolutionError resolution_error = ResolutionError::none;
    std::uint64_t revision = 0;
    std::size_t error_index = no_message_index;
    std::size_t original_text_bytes = 0;
    std::size_t candidate_text_bytes = 0;
    std::vector<Message> messages;
    std::vector<OmissionEvidence> omissions;
    [[nodiscard]] bool ok() const noexcept {
        return status != CompileStatus::rejected && error == CompileError::none;
    }
};

// Produces an owned candidate, not permission to forward it. On failure all
// output vectors are empty; host retains original request. The host must
// separately verify task applicability, template validity, token savings and
// downstream policy before use. Caller prevents mutation during this call.
[[nodiscard]] CompileResult compile_context(const History & history,
    const CompileRequest & request, CompilerLimits limits = {}) noexcept;

} // namespace sco
