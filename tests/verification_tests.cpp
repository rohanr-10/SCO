#include "sco/verification.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <utility>

namespace {
using namespace sco;
void check(bool ok, const char * expr) { if (!ok) { std::cerr << expr << '\n'; std::exit(1); } }
#define CHECK(x) check((x), #x)
constexpr auto plain = MessageKind::plain_text;
struct Fixture {
    History h;
    std::array<MessageView,4> input{{{1,Role::system,"Keep instructions.",plain},
        {2,Role::user,"Python",plain},{3,Role::user,"Python",plain},{4,Role::user,"task",plain}}};
    std::array<SemanticRecord,2> records{{{1,2,0,6,RecordKind::preference},{2,3,0,6,RecordKind::preference}}};
    std::array<SlotDeclaration,2> declarations{{{1,{1,1},UpdateKind::assertion,0},{2,{1,1},UpdateKind::assertion,0}}};
    std::array<OmissionGrant,1> grants{{{1,2,OmissionReason::exact_active_repeat}}};
    CompilerLimits limits;
    CompileRequest request;
    CompileResult candidate;
    Fixture() {
        CHECK(h.append(input).ok()); CHECK(h.annotate(records).ok());
        limits.preserve_tail=1; request={h.revision(),declarations,grants};
        candidate=compile_context(h,request,limits);
        CHECK(candidate.ok() && candidate.status==CompileStatus::candidate);
    }
};
struct Probe { CandidateAssessment result{true,true,true,22,17}; unsigned calls=0; };
CandidateAssessment assess(std::span<const Message> original,std::span<const Message> candidate,void * data) {
    auto & p=*static_cast<Probe *>(data); ++p.calls;
    CHECK(original.size()==4 && candidate.size()==3);
    CHECK(original[0]==candidate[0] && original[2]==candidate[1] && original[3]==candidate[2]);
    return p.result;
}
VerificationResult run(const Fixture & f, Probe & p, bool enabled=true) {
    return verify_candidate(f.h,f.input,f.request,f.candidate,f.limits,assess,&p,enabled);
}
void fallback(const VerificationResult & r, VerificationReason reason) {
    CHECK(r.decision==ForwardDecision::use_original && r.reason==reason);
    CHECK(r.messages.empty() && r.omissions.empty());
}
void approved() {
    Fixture f; Probe p; auto r=run(f,p);
    CHECK(r.decision==ForwardDecision::use_candidate && r.reason==VerificationReason::approved && p.calls==1);
    CHECK(r.messages==f.candidate.messages && r.omissions==f.candidate.omissions);
    CHECK(r.assessment.original_tokens==22 && r.assessment.candidate_tokens==17);
    CHECK(f.h.revision()==f.request.expected_revision && f.h.messages().size()==4);
}
void disabled() {
    Fixture f; Probe p; fallback(run(f,p,false),VerificationReason::not_enabled); CHECK(p.calls==0);
    fallback(verify_candidate(f.h,f.input,f.request,f.candidate),VerificationReason::not_enabled);
}
void original() {
    Fixture f; Probe p;
    const auto saved=f.input;
    for (unsigned i=0;i<4;++i) {
        f.input=saved;
        switch(i) {
            case 0:f.input[1].text="Java";break;
            case 1:f.input[1].role=Role::assistant;break;
            case 2:f.input[1].source_id=99;break;
            default:f.input[1].kind=MessageKind::structured;break;
        }
        fallback(run(f,p),VerificationReason::invalid_original);
    }
    f.input=saved;
    fallback(verify_candidate(f.h,std::span<const MessageView>(f.input).first(3),f.request,f.candidate,f.limits,assess,&p,true),VerificationReason::invalid_original);
    CHECK(p.calls==0);
}
void stale() { Fixture f; Probe p; ++f.request.expected_revision; fallback(run(f,p),VerificationReason::compilation_failed); CHECK(p.calls==0); }
void protected_source() { Fixture f; Probe p; const std::array<std::uint64_t,1> pins{2}; f.request.protected_sources=pins; fallback(run(f,p),VerificationReason::compilation_failed); CHECK(p.calls==0); }
void dependency() { Fixture f; Probe p; const std::array deps{SourceDependency{4,2}}; f.request.dependencies=deps; fallback(run(f,p),VerificationReason::compilation_failed); CHECK(p.calls==0); }
void mismatch() {
    Fixture f; Probe p; const auto saved=f.candidate;
    for(unsigned i=0;i<13;++i) {
        f.candidate=saved;
        switch(i) {
            case 0:f.candidate.messages[1].text="Java";break;
            case 1:f.candidate.messages[1].role=Role::assistant;break;
            case 2:f.candidate.messages[1].source_id=99;break;
            case 3:f.candidate.messages.pop_back();break;
            case 4:std::swap(f.candidate.messages[0],f.candidate.messages[1]);break;
            case 5:f.candidate.omissions[0].retained_source=4;break;
            case 6:f.candidate.omissions[0].grant.witness_record=99;break;
            case 7:++f.candidate.original_text_bytes;break;
            case 8:++f.candidate.candidate_text_bytes;break;
            case 9:++f.candidate.revision;break;
            case 10:f.candidate.status=CompileStatus::unchanged;break;
            case 11:f.candidate.error=CompileError::invalid_grant;break;
            default:f.candidate.omissions.clear();break;
        }
        fallback(run(f,p),VerificationReason::candidate_mismatch);
    }
    CHECK(p.calls==0);
}
void no_reduction() {
    Fixture f; Probe p; f.request.grants={}; f.candidate=compile_context(f.h,f.request,f.limits);
    fallback(run(f,p),VerificationReason::no_reduction); CHECK(p.calls==0);
}
void missing() { Fixture f; fallback(verify_candidate(f.h,f.input,f.request,f.candidate,f.limits,nullptr,nullptr,true),VerificationReason::missing_assessor); }
CandidateAssessment throwing(std::span<const Message>,std::span<const Message>,void *) { throw std::runtime_error("adapter failure"); }
void exception() { Fixture f; fallback(verify_candidate(f.h,f.input,f.request,f.candidate,f.limits,throwing,nullptr,true),VerificationReason::assessment_failed); }
void task() { Fixture f; Probe p; p.result.task_approved=false; fallback(run(f,p),VerificationReason::task_not_approved); CHECK(p.calls==1); }
void templates() { Fixture f; Probe p; p.result.templates_valid=false; fallback(run(f,p),VerificationReason::invalid_template); CHECK(p.calls==1); }
void cache() { Fixture f; Probe p; p.result.cache_policy_approved=false; fallback(run(f,p),VerificationReason::cache_not_approved); CHECK(p.calls==1); }
void counts() { Fixture f; Probe p; p.result.original_tokens=0; fallback(run(f,p),VerificationReason::invalid_token_counts); p.result={true,true,true,22,0}; fallback(run(f,p),VerificationReason::invalid_token_counts); }
void savings() { Fixture f; Probe p; p.result.candidate_tokens=22; fallback(run(f,p),VerificationReason::no_token_savings); p.result.candidate_tokens=23; fallback(run(f,p),VerificationReason::no_token_savings); }
void limits_case() { Fixture f; Probe p; f.limits.preserve_tail=0; fallback(run(f,p),VerificationReason::compilation_failed); CHECK(p.calls==0); }
void ownership() { VerificationResult r; { Fixture f; Probe p; r=run(f,p); } CHECK(r.decision==ForwardDecision::use_candidate && r.messages[1].text=="Python" && r.omissions[0].retained_source==3); }
void concurrent() {
    Fixture f; std::array<std::thread,8> threads;
    for(auto & t:threads) t=std::thread([&f]{for(unsigned i=0;i<50;++i){Probe p; CHECK(run(f,p).decision==ForwardDecision::use_candidate && p.calls==1);}});
    for(auto & t:threads) t.join();
}
} // namespace
int main(int argc,char **argv) {
    if(argc!=2) return 2;
    struct Case {std::string_view name; void (*fn)();};
    const Case cases[]={{"approved",approved},{"disabled",disabled},{"original",original},{"stale",stale},
        {"protected",protected_source},{"dependency",dependency},{"mismatch",mismatch},{"no_reduction",no_reduction},
        {"missing",missing},{"exception",exception},{"task",task},{"templates",templates},{"cache",cache},
        {"counts",counts},{"savings",savings},{"limits",limits_case},{"ownership",ownership},{"concurrent",concurrent}};
    for(const auto & c:cases) if(c.name==argv[1]){c.fn();return 0;}
    return 2;
}
