#include "fault_allocator.hpp"
#include "sco/verification.hpp"
#include "sco/extraction.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <new>
#include <string_view>

namespace {
using namespace sco;
void check(bool ok, const char * expr) { if (!ok) { std::cerr << expr << '\n'; std::exit(1); } }
#define CHECK(x) check((x), #x)
constexpr auto plain = MessageKind::plain_text;
constexpr std::string_view pref = "My preferred programming language is Python.";
constexpr std::array input{
    MessageView{1,Role::system,"Preserve all instructions and constraints.",plain},
    MessageView{2,Role::user,pref,plain}, MessageView{3,Role::user,pref,plain},
    MessageView{4,Role::assistant,"Which database do you prefer?",plain},
    MessageView{5,Role::user,"SQLite.",plain},
    MessageView{6,Role::user,"Please implement the requested application.",plain}};
constexpr std::array records{SemanticRecord{1,2,0,pref.size(),RecordKind::preference},
                             SemanticRecord{2,3,0,pref.size(),RecordKind::preference}};
constexpr std::array declarations{SlotDeclaration{1,{1,1},UpdateKind::assertion,0},
                                  SlotDeclaration{2,{1,1},UpdateKind::assertion,0}};
constexpr std::array grants{OmissionGrant{1,2,OmissionReason::exact_active_repeat}};
constexpr std::array events{PreferenceElicitation{4,5,PreferenceField::database}};
struct Guard {
    explicit Guard(std::size_t n) { fault::arm(n); }
    ~Guard() { fault::disarm(); }
    Guard(const Guard &) = delete;
    Guard & operator=(const Guard &) = delete;
};
template<class F> auto inject(std::size_t n, F fn) { Guard guard(n); return fn(); }
template<class F> void sweep(F fn) {
    // Every earlier index fails persistently. Stop on first successful call.
    for (std::size_t n=0; n<1024; ++n) {
        if (fn(n)) { CHECK(n>0); std::cout << "allocation failure positions=" << n << '\n'; return; }
    }
    CHECK(false);
}
struct Fixture {
    History history;
    CompilerLimits limits;
    CompileRequest request;
    Fixture() {
        CHECK(history.append(input).ok()); CHECK(history.annotate(records).ok());
        limits.preserve_tail=1;
        request={history.revision(),declarations,grants};
    }
    void unchanged() const {
        CHECK(history.revision()==request.expected_revision && history.messages().size()==input.size());
        CHECK(history.records().size()==records.size());
        std::size_t bytes=0;
        for(std::size_t i=0;i<input.size();++i) {
            CHECK(history.messages()[i].source_id==input[i].source_id && history.messages()[i].role==input[i].role && history.messages()[i].text==input[i].text);
            bytes+=input[i].text.size();
        }
        CHECK(history.text_bytes()==bytes);
        for(std::size_t i=0;i<records.size();++i) CHECK(history.records()[i]==records[i]);
    }
};
void prepare() { sweep([](std::size_t n){
    auto r=inject(n,[]{return prepare_context(input);});
    if(r.ok()) { CHECK(r.messages.size()==input.size()); return true; }
    CHECK(r.error==Error::allocation_failure && r.messages.empty() && r.text_bytes==0); return false;
}); }
void append() { sweep([](std::size_t n){
    History h; CHECK(h.append(std::span(input).first(1)).ok());
    const auto rev=h.revision(); const auto bytes=h.text_bytes();
    auto r=inject(n,[&]{return h.append(std::span(input).subspan(1));});
    if(r.ok()) { CHECK(h.messages().size()==input.size() && h.revision()==rev+1); return true; }
    CHECK(r.error==StateError::allocation_failure && h.revision()==rev && h.text_bytes()==bytes && h.messages().size()==1 && h.messages()[0].text==input[0].text);
    CHECK(h.append(std::span(input).subspan(1)).ok()); return false;
}); }
void annotate() { sweep([](std::size_t n){
    History h; CHECK(h.append(input).ok()); CHECK(h.annotate(std::span(records).first(1)).ok());
    const auto rev=h.revision(); auto r=inject(n,[&]{return h.annotate(std::span(records).subspan(1));});
    if(r.ok()) { CHECK(h.records().size()==2 && h.revision()==rev+1); return true; }
    CHECK(r.error==StateError::allocation_failure && h.revision()==rev && h.records().size()==1 && h.records()[0]==records[0]);
    CHECK(h.annotate(std::span(records).subspan(1)).ok()); return false;
}); }
void repetition() { Fixture f; sweep([&](std::size_t n){
    auto r=inject(n,[&]{return detect_repetition(f.history);}); f.unchanged();
    if(r.ok()) { CHECK(r.groups.size()==1 && r.groups[0].record_ids.size()==2); return true; }
    CHECK(r.error==RedundancyError::allocation_failure && r.groups.empty()); return false;
}); }
void resolution() { Fixture f; sweep([&](std::size_t n){
    auto r=inject(n,[&]{return resolve_slots(f.history,f.history.revision(),declarations);}); f.unchanged();
    if(r.ok()) { CHECK(r.slots.size()==1 && r.slots[0].active_records.size()==2); return true; }
    CHECK(r.error==ResolutionError::allocation_failure && r.slots.empty()); return false;
}); }
void compiler() { Fixture f; sweep([&](std::size_t n){
    auto r=inject(n,[&]{return compile_context(f.history,f.request,f.limits);}); f.unchanged();
    if(r.ok()) { CHECK(r.status==CompileStatus::candidate && r.omissions.size()==1); return true; }
    CHECK(r.error==CompileError::allocation_failure || (r.error==CompileError::resolution_failure && r.resolution_error==ResolutionError::allocation_failure));
    CHECK(r.messages.empty() && r.omissions.empty()); return false;
}); }
void extraction() { History h; CHECK(h.append(input).ok());
    for(bool extended: {false,true}) sweep([&](std::size_t n){
        auto r=inject(n,[&]{return extended ? extract_preferences_extended(h,{h.revision()}) : extract_preferences(h,{h.revision()});});
        CHECK(h.revision()==1 && h.records().empty());
        if(r.ok()) { CHECK(r.candidates.size()==2); return true; }
        CHECK(r.error==ExtractionError::allocation_failure && r.candidates.empty() && r.through_source==0); return false;
    });
}
void elicitation() { Fixture f; sweep([&](std::size_t n){
    auto r=inject(n,[&]{return extract_elicited_preferences(f.history,f.history.revision(),events);}); f.unchanged();
    if(r.ok()) { CHECK(r.candidates.size()==1); return true; }
    CHECK(r.error==ElicitationError::allocation_failure && r.candidates.empty()); return false;
}); }
CandidateAssessment assessor(std::span<const Message>,std::span<const Message>,void * data) {
    ++*static_cast<unsigned *>(data);
    // Force an ordinary allocation in the trusted callback; a failure must
    // result in fallback rather than termination. Use explicit operator new.
    void * p=::operator new(64); ::operator delete(p);
    return {true,true,true,100,80}; // fixture counts only
}
void verification() { Fixture f; const auto candidate=compile_context(f.history,f.request,f.limits); CHECK(candidate.ok());
    sweep([&](std::size_t n){
        unsigned calls=0;
        auto r=inject(n,[&]{return verify_candidate(f.history,input,f.request,candidate,f.limits,assessor,&calls,true);}); f.unchanged();
        if(r.decision==ForwardDecision::use_candidate) { CHECK(calls==1 && r.messages==candidate.messages); return true; }
        CHECK(r.messages.empty() && r.omissions.empty());
        CHECK((r.reason==VerificationReason::compilation_failed && calls==0) || (r.reason==VerificationReason::assessment_failed && calls==1)); return false;
    });
}
}
int main(int argc,char **argv) {
    if(argc!=2) return 2;
    struct Case {std::string_view name; void (*fn)();};
    const Case cases[]={{"prepare",prepare},{"append",append},{"annotate",annotate},{"repetition",repetition},{"resolution",resolution},{"compiler",compiler},{"extraction",extraction},{"elicitation",elicitation},{"verification",verification}};
    for(const auto & c:cases) if(c.name==argv[1]) {c.fn();return 0;}
    return 2;
}
