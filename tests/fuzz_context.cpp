#include "sco/verification.hpp"
#include "sco/extraction.hpp"
#include <array>
#include <cstdlib>
#include <string>

namespace {
using namespace sco;
void require(bool value) { if (!value) std::abort(); }
CandidateAssessment assess(std::span<const Message>, std::span<const Message>, void * data) {
    ++*static_cast<unsigned *>(data);
    return {true,true,true,10,9}; // fixture, never an inference measurement
}
}
// Bounded raw-byte and candidate-tampering harness. The fuzzer generates the
// input; no file, network, clock, or nondeterministic state is consulted.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t * data, std::size_t size) {
    using namespace sco;
    if (size==0 || size>4096) return 0;
    const auto selector=data[0];
    const std::string text(reinterpret_cast<const char *>(data+1),size-1);
    constexpr auto plain=MessageKind::plain_text;
    const auto role=static_cast<Role>((selector >> 3U) & 7U);
    const std::array raw{MessageView{1,Role::system,"Preserve instructions.",plain},
                         MessageView{2,role,text,plain}};
    auto validated=prepare_context(raw);
    History raw_history;
    const auto appended=raw_history.append(raw);
    require(validated.ok()==appended.ok());
    if (validated.ok()) {
        require(validated.messages.size()==2 && validated.messages[1].text==text && validated.messages[1].role==role);
        require(raw_history.messages().size()==2 && raw_history.messages()[1]==validated.messages[1]);
        const auto extracted=extract_preferences_extended(raw_history,{raw_history.revision()});
        require(extracted.ok());
        for(const auto & candidate:extracted.candidates) {
            require(role==Role::user && candidate.record.source_id==2 && candidate.record.begin==0 && candidate.record.end==text.size());
            require(candidate.value_begin<candidate.value_end && candidate.value_end<=text.size());
        }
    } else {
        require(validated.messages.empty() && raw_history.messages().empty() && raw_history.revision()==0);
    }
    // A fixed authorized history provides a reachable nontrivial candidate
    // even when arbitrary raw input is invalid UTF-8 or has an unknown role.
    const std::array views{MessageView{1,Role::system,"Preserve instructions.",plain},
        MessageView{2,Role::user,"Python",plain},MessageView{3,Role::user,"Python",plain},
        MessageView{4,Role::assistant,"Okay.",plain},MessageView{5,Role::user,"Current task",plain}};
    History h; require(h.append(views).ok());
    const std::array records{SemanticRecord{1,2,0,6,RecordKind::preference},SemanticRecord{2,3,0,6,RecordKind::preference}};
    require(h.annotate(records).ok());
    const std::array declarations{SlotDeclaration{1,{1,1},UpdateKind::assertion,0},SlotDeclaration{2,{1,1},UpdateKind::assertion,0}};
    const std::array grants{OmissionGrant{1,2,OmissionReason::exact_active_repeat}};
    CompilerLimits limits; limits.preserve_tail=1;
    CompileRequest request{h.revision(),declarations,grants};
    auto candidate=compile_context(h,request,limits); require(candidate.ok() && candidate.omissions.size()==1);
    const auto mutation=selector & 7U;
    const std::array pins{std::uint64_t{2}};
    const std::array dependencies{SourceDependency{5,2}};
    switch(mutation) {
        case 0: break;
        case 1: candidate.messages[0].text.push_back('!'); break;
        case 2: candidate.messages[1].text=text; if(text=="Python") candidate.messages[1].text.push_back('!'); break;
        case 3: candidate.messages[1].role=Role::assistant; break;
        case 4: candidate.omissions[0].retained_source=5; break;
        case 5: ++request.expected_revision; break;
        case 6: request.protected_sources=pins; break;
        case 7: request.dependencies=dependencies; break;
    }
    unsigned calls=0;
    const auto result=verify_candidate(h,views,request,candidate,limits,assess,&calls,true);
    if(mutation==0) require(result.decision==ForwardDecision::use_candidate && result.messages==candidate.messages && calls==1);
    else require(result.decision==ForwardDecision::use_original && result.messages.empty() && result.omissions.empty() && calls==0);
    require(h.revision()==2 && h.messages().size()==views.size());
    return 0;
}
