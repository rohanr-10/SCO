#include "sco/compiler.hpp"

#include <algorithm>
#include <new>
#include <stdexcept>
#include <utility>

namespace sco {
namespace {
constexpr auto absent = no_message_index;

CompileResult fail(CompileError error, std::uint64_t revision,
                   std::size_t index = absent,
                   ResolutionError resolution = ResolutionError::none) noexcept {
    CompileResult result;
    result.error = error;
    result.revision = revision;
    result.error_index = index;
    result.resolution_error = resolution;
    return result;
}

std::size_t source_index(std::span<const Message> messages, std::uint64_t id) noexcept {
    const auto it = std::lower_bound(messages.begin(), messages.end(), id,
        [](const Message & m, std::uint64_t key) { return m.source_id < key; });
    return it == messages.end() || it->source_id != id ? absent :
        static_cast<std::size_t>(it - messages.begin());
}

std::size_t record_index(std::span<const SemanticRecord> records, std::uint64_t id) noexcept {
    const auto it = std::lower_bound(records.begin(), records.end(), id,
        [](const SemanticRecord & r, std::uint64_t key) { return r.record_id < key; });
    return it == records.end() || it->record_id != id ? absent :
        static_cast<std::size_t>(it - records.begin());
}

struct RecordState {
    std::size_t source = absent;
    std::size_t slot = absent;
    std::uint64_t replacement = 0;
    bool active = false;
};

struct SourceState {
    std::size_t annotations = 0;
    std::size_t grant = absent;
    std::size_t witness = absent;
    bool protected_source = false;
};
} // namespace

CompileResult compile_context(const History & history, const CompileRequest & request,
                              CompilerLimits limits) noexcept {
    const auto revision = history.revision();
    if (limits.max_grants == 0 || limits.max_grants > max_supported_messages ||
        limits.max_dependencies == 0 || limits.max_dependencies > max_supported_records ||
        limits.preserve_tail == 0 || limits.preserve_tail > max_supported_messages ||
        limits.resolution.max_declarations == 0 || limits.resolution.max_declarations > max_supported_records ||
        limits.resolution.max_comparison_bytes == 0 ||
        limits.resolution.max_comparison_bytes > max_supported_comparison_bytes) {
        return fail(CompileError::invalid_limits, revision);
    }
    if (!history.valid_configuration()) return fail(CompileError::invalid_history, revision);
    if (request.expected_revision != revision) return fail(CompileError::stale_revision, revision);
    if (request.grants.size() > limits.max_grants || request.dependencies.size() > limits.max_dependencies ||
        request.protected_sources.size() > max_supported_messages ||
        request.declarations.size() > limits.resolution.max_declarations) {
        return fail(CompileError::request_limit, revision);
    }
    const auto messages = history.messages();
    const auto records = history.records();
    try {
        const auto resolution = resolve_slots(history, revision, request.declarations, limits.resolution);
        if (!resolution.ok()) return fail(CompileError::resolution_failure, revision,
                                           resolution.error_index, resolution.error);
        std::vector<SourceState> sources(messages.size());
        std::vector<RecordState> states(records.size());
        const auto tail = messages.size() - std::min(messages.size(), limits.preserve_tail);
        bool last_user_seen = false;
        for (auto i = messages.size(); i > 0;) {
            --i;
            const bool user = messages[i].role == Role::user;
            sources[i].protected_source = !user || i >= tail || !last_user_seen;
            if (user) last_user_seen = true;
        }
        for (std::size_t i = 0; i < records.size(); ++i) {
            const auto source = source_index(messages, records[i].source_id);
            if (source == absent) return fail(CompileError::invalid_history, revision);
            states[i].source = source;
            ++sources[source].annotations;
        }
        for (std::size_t i = 0; i < request.dependencies.size(); ++i) {
            const auto & d = request.dependencies[i];
            const auto dependent = source_index(messages, d.dependent_source);
            const auto required = source_index(messages, d.required_source);
            if (dependent == absent || required == absent || dependent == required) {
                return fail(CompileError::invalid_dependency, revision, i);
            }
            // Conservatively pin every prerequisite, even if its dependent is omitted.
            sources[required].protected_source = true;
        }
        for (std::size_t i = 0; i < request.protected_sources.size(); ++i) {
            const auto source = source_index(messages, request.protected_sources[i]);
            if (source == absent) return fail(CompileError::invalid_protection, revision, i);
            sources[source].protected_source = true;
        }
        // Recompute trusted structural evidence from this exact history; never
        // accept an externally constructed ResolutionResult as authorization.
        for (std::size_t i = 0; i < resolution.slots.size(); ++i) {
            const auto & slot = resolution.slots[i];
            for (const auto id : slot.active_records) {
                const auto r = record_index(records, id);
                if (r == absent) return fail(CompileError::invalid_history, revision);
                states[r].slot = i;
                states[r].active = true;
            }
            for (const auto & edge : slot.replacements) {
                const auto r = record_index(records, edge.previous);
                if (r == absent) return fail(CompileError::invalid_history, revision);
                states[r].slot = i;
                states[r].replacement = edge.replacement;
            }
        }
        for (std::size_t i = 0; i < request.grants.size(); ++i) {
            const auto & g = request.grants[i];
            const auto a = record_index(records, g.omit_record);
            const auto b = record_index(records, g.witness_record);
            if (a == absent || b == absent || a == b ||
                (g.reason != OmissionReason::exact_active_repeat && g.reason != OmissionReason::explicit_replacement)) {
                return fail(CompileError::invalid_grant, revision, i);
            }
            const auto & old = states[a];
            const auto & witness = states[b];
            const auto & ra = records[a];
            const auto & rb = records[b];
            const auto & ma = messages[old.source];
            const auto & mb = messages[witness.source];
            // No substring removal, role rewriting, implicit classification,
            // or removal of constraints/requests. Require unique full records.
            if (old.source >= witness.source || ma.role != Role::user || mb.role != Role::user ||
                (ra.kind != RecordKind::fact && ra.kind != RecordKind::preference) || ra.kind != rb.kind ||
                ra.begin != 0 || rb.begin != 0 || ra.end != ma.text.size() || rb.end != mb.text.size() ||
                sources[old.source].annotations != 1 || sources[witness.source].annotations != 1 ||
                old.slot == absent || old.slot != witness.slot || !witness.active ||
                resolution.slots[old.slot].multiple_values) {
                return fail(CompileError::invalid_grant, revision, i);
            }
            // A conflict-free slot compares all active values against its
            // representative. Both active therefore implies exact equality.
            const bool valid = g.reason == OmissionReason::exact_active_repeat ? old.active :
                !old.active && old.replacement == g.witness_record;
            if (!valid) return fail(CompileError::invalid_grant, revision, i);
            auto & source = sources[old.source];
            if (source.protected_source) return fail(CompileError::protected_source, revision, i);
            if (source.grant != absent) return fail(CompileError::duplicate_omission, revision, i);
            source.grant = i;
            source.witness = witness.source;
        }
        for (const auto & source : sources) {
            if (source.grant != absent && sources[source.witness].grant != absent) {
                return fail(CompileError::omitted_witness, revision, source.grant);
            }
        }
        CompileResult result;
        result.revision = revision;
        result.original_text_bytes = history.text_bytes();
        result.messages.reserve(messages.size() - request.grants.size());
        result.omissions.reserve(request.grants.size());
        for (std::size_t i = 0; i < messages.size(); ++i) {
            const auto & source = sources[i];
            if (source.grant == absent) {
                result.messages.push_back(messages[i]);
                result.candidate_text_bytes += messages[i].text.size();
            } else {
                result.omissions.push_back({messages[i].source_id, messages[source.witness].source_id,
                                            request.grants[source.grant]});
            }
        }
        result.status = result.omissions.empty() ? CompileStatus::unchanged : CompileStatus::candidate;
        return result;
    } catch (const std::bad_alloc &) {
        return fail(CompileError::allocation_failure, revision);
    } catch (const std::length_error &) {
        return fail(CompileError::allocation_failure, revision);
    }
}
} // namespace sco
