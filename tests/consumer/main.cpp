#include "sco/projection_gate.hpp"
#include <sco/compiler.hpp>
#include <sco/projection.hpp>
#include <sco/projection_session.hpp>
#include <sco/cache_policy.hpp>
#include <sco/verification.hpp>
#include <sco/extraction.hpp>
#include <array>
int main() {
    const std::array input{sco::MessageView{1, sco::Role::user, "Preserve this.", sco::MessageKind::plain_text},
                           sco::MessageView{2, sco::Role::user, "Python", sco::MessageKind::plain_text},
                           sco::MessageView{3, sco::Role::user, "C++", sco::MessageKind::plain_text}};
    auto r = sco::prepare_context(input);
    sco::History history;
    const std::array records{sco::SemanticRecord{1, 1, 0, 8, sco::RecordKind::request},
                             sco::SemanticRecord{2, 2, 0, 6, sco::RecordKind::preference},
                             sco::SemanticRecord{3, 3, 0, 3, sco::RecordKind::preference}};
    if (!r.ok() || r.messages.size() != input.size() || r.messages[0].text != input[0].text ||
        !history.append(input).ok() || !history.annotate(records).ok() ||
        history.record_text(1) != "Preserve" || !sco::detect_repetition(history).ok()) return 1;
    const std::array declarations{sco::SlotDeclaration{2, {1,1}, sco::UpdateKind::assertion, 0},
                                  sco::SlotDeclaration{3, {1,1}, sco::UpdateKind::replacement, 2}};
    const auto state = sco::resolve_slots(history, history.revision(), declarations);
    const std::array grants{sco::OmissionGrant{2,3,sco::OmissionReason::explicit_replacement}};
    sco::CompilerLimits limits;
    limits.preserve_tail = 1;
    const auto candidate = sco::compile_context(history, {history.revision(),declarations,grants}, limits);
    const bool previous_ok = candidate.ok() && candidate.status == sco::CompileStatus::candidate &&
        candidate.messages.size() == 2 && candidate.messages[1].text == "C++" &&
        candidate.omissions.size() == 1 && candidate.omissions[0].omitted_source == 2 && state.ok() && state.slots.size() == 1 && !state.slots[0].multiple_values &&
        state.slots[0].active_records == std::vector<std::uint64_t>{3} &&
        state.slots[0].replacements == std::vector<sco::ReplacementEdge>{{2,3}} &&
        history.messages().size() == 3;
    if (!previous_ok) return 1;
    const auto gate = sco::verify_candidate(history,input,{history.revision(),declarations,grants},
        candidate,limits,[](std::span<const sco::Message>,std::span<const sco::Message>,void *) {
            return sco::CandidateAssessment{true,true,true,20,16}; // test fixture, not model token counts
        },nullptr,true);
    if (gate.decision != sco::ForwardDecision::use_candidate || gate.messages != candidate.messages) return 1;
    const std::array<std::int32_t,4> full_tokens{1,2,3,4};
    const std::array<std::int32_t,2> reduced_tokens{1,4};
    if (!sco::assess_cache_work({full_tokens,reduced_tokens,{},sco::CacheWorkMode::no_reuse,true}).permits_candidate() ||
        sco::assess_cache_work({full_tokens,reduced_tokens,full_tokens,sco::CacheWorkMode::isolated_prefix,true}).permits_candidate()) return 1;
    sco::History preferences;
    const std::array raw{sco::MessageView{1,sco::Role::user,"My preferred database is SQLite.",sco::MessageKind::plain_text}};
    if (!preferences.append(raw).ok()) return 1;
    const auto extracted=sco::extract_preferences(preferences,{preferences.revision()});
    if (!extracted.ok() || extracted.candidates.size()!=1 ||
        extracted.candidates[0].field!=sco::PreferenceField::database || !preferences.records().empty()) return 1;
    const auto extended=sco::extract_preferences_extended(preferences,{preferences.revision()});
    if (!extended.ok() || extended.candidates != extracted.candidates) return 1;
    sco::History elicited;
    const std::array pair{sco::MessageView{1,sco::Role::assistant,sco::preference_question(sco::PreferenceField::database),sco::MessageKind::plain_text},
                          sco::MessageView{2,sco::Role::user,"SQLite.",sco::MessageKind::plain_text}};
    if (!elicited.append(pair).ok()) return 1;
    const std::array events{sco::PreferenceElicitation{1,2,sco::PreferenceField::database}};
    const auto confirmed = sco::extract_elicited_preferences(elicited,elicited.revision(),events);
    if (!confirmed.ok() || confirmed.candidates.size()!=1 || confirmed.candidates[0].value_end!=6 || !elicited.records().empty()) return 1;
    const std::array fields{sco::ProjectionFieldView{1,"l",sco::Role::user,
        sco::ProjectionFieldKind::immutable_snapshot,"state","data",{"o","d","s","schema","obj","1"},"auth",true,true},
        sco::ProjectionFieldView{2,"l",sco::Role::user,
        sco::ProjectionFieldKind::immutable_snapshot,"state","data",{"o","d","s","schema","obj","1"},"auth",true,true}};
    const auto projection=sco::plan_ingestion_projection({"l",fields,{},true});
    if (!projection.ok() || projection.new_omissions!=1 || projection.dispositions[1].witness_source!=1) return 1;
    sco::ProjectionSession session("l");
    if (!session.admit(fields).ok()) return 1;
    const auto local=session.prepare("local test");
    if (!local.ok() || local.plan.dispositions.size()!=2 || !session.reserve_local(local.plan).ok() ||
        !session.begin_local(local.plan).ok() || !session.finish_local(local.plan,sco::ProjectionOutcome::accepted,"test").ok() ||
        session.state().f!=1) return 1;
    if (sco::assess_projection_evidence(session,local.plan,{}).conditional_candidate()) return 1;
    const std::array proposed{extracted.candidates[0].record};
    return preferences.annotate(proposed).ok() && preferences.record_text(proposed[0].record_id)==raw[0].text ? 0 : 1;
}
