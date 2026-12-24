#include "sco/compiler.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <random>
#include <thread>

namespace {
using namespace sco;
void check(bool ok, const char * expr) { if (!ok) { std::cerr << expr << '\n'; std::exit(1); } }
#define CHECK(x) check((x), #x)
MessageView msg(std::uint64_t id, std::string_view text, Role role = Role::user) {
    return {id, role, text, MessageKind::plain_text};
}
SemanticRecord rec(std::uint64_t id, std::uint64_t source, std::size_t len = 1,
                   RecordKind kind = RecordKind::fact) {
    return {id, source, 0, len, kind};
}
SlotDeclaration assertion(std::uint64_t id, std::uint64_t scope = 1) {
    return {id, {scope, 1}, UpdateKind::assertion, 0};
}
SlotDeclaration replacement_decl(std::uint64_t id, std::uint64_t previous) {
    return {id, {1, 1}, UpdateKind::replacement, previous};
}
OmissionGrant grant(std::uint64_t a, std::uint64_t b,
                    OmissionReason why = OmissionReason::exact_active_repeat) { return {a,b,why}; }
CompilerLimits limits() { CompilerLimits l; l.preserve_tail = 1; return l; }
CompileResult run(const History & h, std::span<const SlotDeclaration> d = {},
                  std::span<const OmissionGrant> g = {}, CompilerLimits l = limits(),
                  std::span<const SourceDependency> deps = {},
                  std::span<const std::uint64_t> pins = {}) {
    return compile_context(h,{h.revision(),d,g,deps,pins},l);
}
void rejected(const CompileResult & r, CompileError error) {
    CHECK(!r.ok() && r.status == CompileStatus::rejected && r.error == error);
    CHECK(r.messages.empty() && r.omissions.empty() && r.candidate_text_bytes == 0);
}
void sample(History & h, std::string_view b = "a", Role role = Role::user,
            RecordKind kind = RecordKind::fact) {
    CHECK(h.append(std::array{msg(10,"a",role),msg(20,b),msg(30,"task")}).ok());
    CHECK(h.annotate(std::array{rec(1,10,1,kind),rec(2,20,b.size(),kind)}).ok());
}
const std::array repeated{assertion(1),assertion(2)};
const std::array omit{grant(1,2)};
void unchanged() {
    History h; CHECK(run(h).ok() && run(h).messages.empty()); sample(h);
    const auto r=run(h,repeated);
    CHECK(r.ok() && r.status == CompileStatus::unchanged && r.omissions.empty());
    CHECK(r.messages == std::vector<Message>(h.messages().begin(),h.messages().end()));
    CHECK(r.original_text_bytes == r.candidate_text_bytes && r.revision == h.revision());
}
void repeat() {
    History h; sample(h); const auto revision=h.revision();
    const auto r=run(h,repeated,omit);
    CHECK(r.ok() && r.status == CompileStatus::candidate && r.messages.size()==2);
    CHECK(r.messages[0]==h.messages()[1] && r.messages[1]==h.messages()[2]);
    CHECK((r.omissions==std::vector<OmissionEvidence>{{10,20,omit[0]}}));
    CHECK(r.original_text_bytes==6 && r.candidate_text_bytes==5);
    CHECK(h.revision()==revision && h.messages().size()==3 && h.records().size()==2);
}
void replacement() {
    History h; sample(h,"bb");
    const auto r=run(h,std::array{assertion(1),replacement_decl(2,1)},
        std::array{grant(1,2,OmissionReason::explicit_replacement)});
    CHECK(r.ok() && r.messages.size()==2 && r.messages[0].text=="bb");
    rejected(run(h,std::array{assertion(1),replacement_decl(2,1)},omit),CompileError::invalid_grant);
    rejected(run(h,repeated,std::array{grant(1,2,OmissionReason::explicit_replacement)}),CompileError::invalid_grant);
}
void conflict() {
    History h; sample(h,"b"); rejected(run(h,repeated,omit),CompileError::invalid_grant);
    History x; CHECK(x.append(std::array{msg(1,"a"),msg(2,"b"),msg(3,"c"),msg(4,"task")}).ok());
    CHECK(x.annotate(std::array{rec(1,1),rec(2,2),rec(3,3)}).ok());
    rejected(run(x,std::array{assertion(1),replacement_decl(2,1),assertion(3)},
        std::array{grant(1,2,OmissionReason::explicit_replacement)}),CompileError::invalid_grant);
}
void scope() { History h; sample(h); rejected(run(h,std::array{assertion(1),assertion(2,2)},omit),CompileError::invalid_grant); }
void role() {
    for (auto role : {Role::system,Role::developer,Role::assistant}) {
        History h; sample(h,"a",role); rejected(run(h,repeated,omit),CompileError::invalid_grant);
    }
}
void kind() {
    History h; sample(h,"a",Role::user,RecordKind::constraint);
    rejected(run(h,repeated,omit),CompileError::invalid_grant);
    History p; sample(p,"a",Role::user,RecordKind::preference); CHECK(run(p,repeated,omit).ok());
}
void partial() {
    History h; CHECK(h.append(std::array{msg(1,"a more"),msg(2,"a"),msg(3,"task")}).ok());
    CHECK(h.annotate(std::array{rec(1,1),rec(2,2)}).ok()); rejected(run(h,repeated,omit),CompileError::invalid_grant);
    History w; CHECK(w.append(std::array{msg(1,"a"),msg(2,"a more"),msg(3,"task")}).ok());
    CHECK(w.annotate(std::array{rec(1,1),rec(2,2)}).ok()); rejected(run(w,repeated,omit),CompileError::invalid_grant);
}
void annotations() {
    History h; sample(h); CHECK(h.annotate(std::array{rec(3,10,1,RecordKind::unknown)}).ok());
    rejected(run(h,repeated,omit),CompileError::invalid_grant);
    History w; sample(w); CHECK(w.annotate(std::array{rec(3,20)}).ok());
    rejected(run(w,repeated,omit),CompileError::invalid_grant);
}
void protected_tail() {
    History h; sample(h); rejected(run(h,repeated,omit,CompilerLimits{}),CompileError::protected_source);
    auto l=limits(); l.preserve_tail=3; rejected(run(h,repeated,omit,l),CompileError::protected_source);
}
void dependency() {
    History h; sample(h);
    rejected(run(h,repeated,omit,limits(),std::array{SourceDependency{30,10}}),CompileError::protected_source);
    rejected(run(h,repeated,omit,limits(),std::array{SourceDependency{40,10}}),CompileError::invalid_dependency);
    rejected(run(h,repeated,omit,limits(),std::array{SourceDependency{10,10}}),CompileError::invalid_dependency);
    CHECK(run(h,repeated,omit,limits(),std::array{SourceDependency{30,20}}).ok());
}
void protection() {
    History h; sample(h);
    rejected(run(h,repeated,omit,limits(),{},std::array<std::uint64_t,1>{10}),CompileError::protected_source);
    rejected(run(h,repeated,omit,limits(),{},std::array<std::uint64_t,1>{99}),CompileError::invalid_protection);
}
void stale() { History h; sample(h); rejected(compile_context(h,{h.revision()-1,repeated,omit}),CompileError::stale_revision); }
void invalid() {
    History h; sample(h);
    rejected(run(h,repeated,std::array{grant(99,2)}),CompileError::invalid_grant);
    rejected(run(h,repeated,std::array{grant(1,1)}),CompileError::invalid_grant);
    rejected(run(h,repeated,std::array{grant(1,2,static_cast<OmissionReason>(255))}),CompileError::invalid_grant);
    rejected(run(h,{},omit),CompileError::invalid_grant);
    History x({Limits{},0}); rejected(run(x),CompileError::invalid_history);
}
void duplicate() { History h; sample(h); rejected(run(h,repeated,std::array{omit[0],omit[0]}),CompileError::duplicate_omission); }
void witness() {
    History h; CHECK(h.append(std::array{msg(1,"a"),msg(2,"a"),msg(3,"a"),msg(4,"task")}).ok());
    CHECK(h.annotate(std::array{rec(1,1),rec(2,2),rec(3,3)}).ok());
    const std::array d{assertion(1),assertion(2),assertion(3)};
    rejected(run(h,d,std::array{grant(1,2),grant(2,3)}),CompileError::omitted_witness);
    const auto r=run(h,d,std::array{grant(2,3),grant(1,3)});
    CHECK(r.ok() && r.omissions.size()==2 && r.omissions[0].omitted_source==1 && r.messages.size()==2);
}
void limit_cases() {
    History h; sample(h); auto l=limits(); l.max_grants=0;
    rejected(run(h,repeated,omit,l),CompileError::invalid_limits);
    l=limits(); l.preserve_tail=0; rejected(run(h,repeated,omit,l),CompileError::invalid_limits);
    l=limits(); l.max_grants=1; rejected(run(h,repeated,std::array{omit[0],omit[0]},l),CompileError::request_limit);
    l=limits(); l.max_dependencies=1;
    rejected(run(h,repeated,omit,l,std::array{SourceDependency{30,20},SourceDependency{10,20}}),CompileError::request_limit);
}
void resolution_failure() {
    History h; sample(h); const auto r=run(h,std::array{assertion(1),assertion(1)},omit);
    rejected(r,CompileError::resolution_failure); CHECK(r.resolution_error==ResolutionError::duplicate_record);
    History w; CHECK(w.append(std::array{msg(1,"abc"),msg(2,"abc"),msg(3,"task")}).ok());
    CHECK(w.annotate(std::array{rec(1,1,3),rec(2,2,3)}).ok()); auto l=limits(); l.resolution.max_comparison_bytes=2;
    const auto b=run(w,repeated,omit,l); rejected(b,CompileError::resolution_failure); CHECK(b.resolution_error==ResolutionError::comparison_limit);
}
void chronology() {
    History h; CHECK(h.append(std::array{msg(1,"a"),msg(2,"a"),msg(3,"task")}).ok());
    CHECK(h.annotate(std::array{rec(1,2),rec(2,1)}).ok());
    rejected(run(h,repeated,omit),CompileError::invalid_grant);
    const auto r=run(h,repeated,std::array{grant(2,1)}); CHECK(r.ok() && r.omissions[0].omitted_source==1);
}
void oracle() {
    std::mt19937 rng(511);
    for (std::size_t trial=0; trial<250; ++trial) {
        History h; std::vector<MessageView> input; std::vector<SemanticRecord> records;
        std::vector<SlotDeclaration> declarations; std::vector<OmissionGrant> grants;
        std::vector<Message> expected; std::vector<OmissionEvidence> evidence;
        constexpr std::uint64_t n=16;
        for (std::uint64_t id=1;id<=n;++id) {
            input.push_back(msg(id,"x")); records.push_back(rec(id,id)); declarations.push_back(assertion(id));
            if (id<n && (rng()%2U)==0) { grants.push_back(grant(id,n)); evidence.push_back({id,n,grants.back()}); }
            else expected.push_back({id,Role::user,"x"});
        }
        CHECK(h.append(input).ok() && h.annotate(records).ok());
        const auto r=run(h,declarations,grants);
        CHECK(r.ok() && r.messages==expected && r.omissions==evidence && r.candidate_text_bytes==expected.size());
        CHECK(r.original_text_bytes==n && h.messages().size()==n);
    }
}
void concurrent() {
    History h; sample(h);
    auto worker=[&] { for (int i=0;i<100;++i) { const auto r=run(h,repeated,omit); CHECK(r.ok() && r.messages.size()==2); } };
    std::thread a(worker),b(worker); a.join(); b.join();
}
void preservation() {
    History h;
    CHECK(h.append(std::array{msg(1,"system",Role::system),msg(2,"developer",Role::developer),
        msg(3,"fact"),msg(4,"assistant",Role::assistant),msg(5,"unknown"),msg(6,"fact"),
        msg(7,"constraint"),msg(8,"current task")}).ok());
    CHECK(h.annotate(std::array{rec(1,3,4),rec(2,6,4),rec(3,7,10,RecordKind::constraint)}).ok());
    const auto r=run(h,repeated,omit);
    CHECK(r.ok() && r.messages.size()==7 && r.omissions.size()==1);
    std::vector<Message> expected;
    for (const auto & m:h.messages()) if (m.source_id!=3) expected.push_back(m);
    CHECK(r.messages==expected && r.original_text_bytes-r.candidate_text_bytes==4);
}
void chain() {
    History h; CHECK(h.append(std::array{msg(1,"a"),msg(2,"b"),msg(3,"c"),msg(4,"task")}).ok());
    CHECK(h.annotate(std::array{rec(1,1),rec(2,2),rec(3,3)}).ok());
    const std::array d{assertion(1),replacement_decl(2,1),replacement_decl(3,2)};
    const auto why=OmissionReason::explicit_replacement;
    rejected(run(h,d,std::array{grant(1,2,why)}),CompileError::invalid_grant);
    rejected(run(h,d,std::array{grant(1,3,why)}),CompileError::invalid_grant);
    const auto r=run(h,d,std::array{grant(2,3,why)});
    CHECK(r.ok() && r.messages.size()==3 && r.messages[0].source_id==1 && r.omissions[0].omitted_source==2);
}
void unicode() {
    constexpr std::string_view value="\xE2\x82\xAC";
    History h; CHECK(h.append(std::array{msg(1,value),msg(2,value),msg(3,"task")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,value.size()),rec(2,2,value.size())}).ok());
    const auto r=run(h,repeated,omit);
    CHECK(r.ok() && r.messages[0].text==value && r.original_text_bytes-r.candidate_text_bytes==3);
}
void atomic() {
    History h; sample(h); const auto revision=h.revision();
    rejected(run(h,repeated,std::array{grant(1,2),grant(99,2)}),CompileError::invalid_grant);
    CHECK(h.revision()==revision && h.messages().size()==3 && h.records().size()==2);
    CHECK(run(h,repeated,omit).ok());
}
void ownership() {
    CompileResult r;
    { History h; sample(h); r=run(h,repeated,omit); CHECK(r.ok()); CHECK(h.append(std::array{msg(40,"later")}).ok()); }
    CHECK(r.messages.size()==2 && r.messages[1].text=="task" && r.omissions[0].retained_source==20);
}
} // namespace
int main(int argc,char **argv) {
    if (argc!=2) return 2;
    const std::string_view name=argv[1];
    struct Case {std::string_view name; void (*fn)();};
    const Case cases[]={{"unchanged",unchanged},{"repeat",repeat},{"replacement",replacement},
        {"conflict",conflict},{"scope",scope},{"role",role},{"kind",kind},{"partial",partial},
        {"annotations",annotations},{"protected_tail",protected_tail},{"dependency",dependency},
        {"protection",protection},{"stale",stale},{"invalid",invalid},{"duplicate",duplicate},
        {"witness",witness},{"limits",limit_cases},{"resolution_failure",resolution_failure},
        {"chronology",chronology},{"oracle",oracle},{"concurrent",concurrent},{"ownership",ownership},
        {"preservation",preservation},{"chain",chain},{"unicode",unicode},{"atomic",atomic}};
    for (const auto & c:cases) if (c.name==name) { c.fn(); return 0; }
    return 2;
}
