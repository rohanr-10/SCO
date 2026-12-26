#include "sco/projection_gate.hpp"
#include "fault_allocator.hpp"
#include <array>
#include <cstdlib>
#include <iostream>

namespace {
using namespace sco;
using R=ProjectionGateReason;
void check(bool value,const char * expression) {
    if (!value) { std::cerr << expression << '\n'; std::exit(1); }
}
#define CHECK(x) check((x),#x)
ProjectionFieldView snapshot(std::uint64_t id) {
    return {id,"life",Role::user,ProjectionFieldKind::immutable_snapshot,"payload","data",
        {"origin","domain","scope","schema","object","v1"},"contract",true,true};
}
ProjectionFieldView protected_field(std::uint64_t id) {
    return {id,"life",Role::user,ProjectionFieldKind::protected_field,"request","metadata",{}, {},false,false};
}
LocalProjectionPlan plan(const ProjectionSession & s,ProjectionMode mode=ProjectionMode::project_new) {
    auto p=s.prepare("config",mode); CHECK(p.ok()); return std::move(p.plan);
}
void commit(ProjectionSession & s,const LocalProjectionPlan & p) {
    CHECK(s.reserve_local(p).ok()); CHECK(s.begin_local(p).ok());
    CHECK(s.finish_local(p,ProjectionOutcome::accepted,"local evidence").ok());
}
struct Fixture {
    ProjectionSession session{"life",{},true};
    std::array<ProjectionFieldView,4> full{snapshot(1),protected_field(2),snapshot(3),protected_field(4)};
    std::array<ProjectionFieldView,3> reduced{full[0],full[1],full[3]};
    std::array<ProjectionActiveWitness,1> witnesses{{{3,1,"contract"}}};
    std::array<std::int32_t,8> original{1,2,3,4,5,6,7,8};
    std::array<std::int32_t,5> candidate{1,2,3,7,8};
    std::array<std::int32_t,3> resident{1,2,3};
    LocalProjectionPlan p;
    Fixture() {
        CHECK(session.admit(std::span(full).first(2)).ok()); commit(session,plan(session,ProjectionMode::retain_new));
        CHECK(session.admit(std::span(full).last(2)).ok()); p=plan(session);
    }
    ProjectionGateRequest request() const {
        return {{"config",full,original},{"config",reduced,candidate},witnesses,resident,CacheWorkMode::isolated_prefix,true};
    }
    ProjectionGateResult assess(const ProjectionGateRequest & q) const { return assess_projection_evidence(session,p,q); }
};
void positive() {
    Fixture f; const auto before=f.session.state(); const auto q=f.request();
    const auto r=f.assess(q); CHECK(r.conditional_candidate() && r.new_omissions==1);
    CHECK(r.work.original_reused==3 && r.work.candidate_reused==3 && r.work.original_new==5 && r.work.candidate_new==2);
    CHECK(f.session.state()==before && f.session.committed().size()==2);
    auto cold=q; cold.cache_mode=CacheWorkMode::no_reuse; cold.resident={};
    CHECK(f.assess(cold).conditional_candidate());
    CHECK(!assess_projection_evidence(f.session,f.p,q,{8,4}).conditional_candidate());
}
void defaults() {
    Fixture f; auto q=f.request(); q.enabled=false; CHECK(f.assess(q).reason==R::disabled);
    ProjectionSession s("life"); CHECK(s.admit(f.full).ok());
    q.enabled=true; CHECK(!assess_projection_evidence(s,f.p,q).conditional_candidate());
    ProjectionSession no_repeat("life",{},true); CHECK(no_repeat.admit(std::span(f.full).first(2)).ok());
    const auto p=plan(no_repeat); q.original.fields=std::span(f.full).first(2); q.candidate.fields=q.original.fields; q.active_witnesses={};
    CHECK(assess_projection_evidence(no_repeat,p,q).reason==R::no_new_omission);
}
void stale() {
    Fixture f; auto p=f.p; ++p.attempt;
    CHECK(assess_projection_evidence(f.session,p,f.request()).reason==R::stale_or_rejected_plan);
    p=f.p; p.dispositions[2].witness_source=2;
    CHECK(assess_projection_evidence(f.session,p,f.request()).reason==R::stale_or_rejected_plan);
    p=f.p; p.lifetime="foreign"; CHECK(!assess_projection_evidence(f.session,p,f.request()).conditional_candidate());
    CHECK(f.session.reserve_local(f.p).ok()); CHECK(f.assess(f.request()).reason==R::stale_or_rejected_plan);
    CHECK(f.session.cancel_local(f.p).ok()); CHECK(!f.assess(f.request()).conditional_candidate());
}
void manifest() {
    Fixture f; auto q=f.request(); q.original.binding="other"; CHECK(f.assess(q).reason==R::invalid_evidence);
    q=f.request(); q.candidate.fields=std::span(f.reduced).first(2); CHECK(f.assess(q).reason==R::manifest_mismatch);
    q=f.request(); q.original.fields=f.reduced; CHECK(f.assess(q).reason==R::manifest_mismatch);
    const auto saved=f.reduced;
    for (int i=0;i<9;++i) {
        f.reduced=saved;
        switch(i) {
            case 0: f.reduced[0].payload="different"; break;
            case 1: f.reduced[2].role=Role::assistant; break;
            case 2: f.reduced[0].identity.version="v2"; break;
            case 3: f.reduced[2].metadata="other"; break;
            case 4: f.reduced[0].authorization="other"; break;
            case 5: f.reduced[0].lifetime="foreign"; break;
            case 6: f.reduced[0].repeat_authorized=false; break;
            case 7: f.reduced[0].envelope_omission_safe=false; break;
            case 8: std::swap(f.reduced[0],f.reduced[1]); break;
        }
        CHECK(f.assess(f.request()).reason==R::manifest_mismatch);
    }
}
void authorization() {
    Fixture f; auto q=f.request(); q.active_witnesses={}; CHECK(f.assess(q).reason==R::witness_mismatch);
    f.witnesses[0].authorization="revoked"; CHECK(f.assess(f.request()).reason==R::witness_mismatch);
    f.witnesses[0]={3,2,"contract"}; CHECK(f.assess(f.request()).reason==R::witness_mismatch);
    f.witnesses[0]={4,1,"contract"}; CHECK(f.assess(f.request()).reason==R::witness_mismatch);
}
void prior() {
    Fixture f; commit(f.session,f.p);
    const std::array batch{snapshot(5),protected_field(6)}; CHECK(f.session.admit(batch).ok());
    const auto p=plan(f.session);
    const std::array full{f.full[0],f.full[1],f.full[3],batch[0],batch[1]};
    const std::array reduced{f.full[0],f.full[1],f.full[3],batch[1]};
    const std::array<ProjectionActiveWitness,2> active{{{3,1,"contract"},{5,1,"contract"}}};
    auto q=f.request(); q.original.fields=full; q.candidate.fields=reduced; q.active_witnesses=active;
    CHECK(assess_projection_evidence(f.session,p,q).conditional_candidate());
    q.active_witnesses=std::span(active).last(1); CHECK(assess_projection_evidence(f.session,p,q).reason==R::witness_mismatch);
    q.active_witnesses=active; q.original.fields=f.full; CHECK(!assess_projection_evidence(f.session,p,q).conditional_candidate());
    f.session.invalidate(); CHECK(!assess_projection_evidence(f.session,p,q).conditional_candidate());
}
void cache() {
    Fixture f; auto q=f.request(); q.cache_mode=CacheWorkMode::unknown; CHECK(f.assess(q).reason==R::cache_rejected);
    q=f.request(); const std::array<std::int32_t,3> bad{1,-1,3}; q.candidate.tokens=bad;
    CHECK(f.assess(q).reason==R::cache_rejected);
    q=f.request(); q.candidate.tokens=f.original; CHECK(f.assess(q).reason==R::cache_rejected);
    const std::array<std::int32_t,4> shorter{1,2,9,8}; q=f.request(); q.candidate.tokens=shorter;
    CHECK(f.assess(q).reason==R::prefix_regression); // still fewer new tokens, loses one reusable token
    q=f.request(); q.resident=f.original; CHECK(f.assess(q).reason==R::cache_rejected);
}
void allocation() {
    Fixture f; const auto before=f.session.state(); std::size_t rejected=0; bool success=false;
    for (std::size_t n=0;n<128;++n) {
        fault::arm(n); const auto r=f.assess(f.request()); fault::disarm();
        CHECK(f.session.state()==before);
        if (r.conditional_candidate()) { success=true; break; }
        CHECK(r.reason==R::stale_or_rejected_plan); ++rejected;
    }
    CHECK(success && rejected>0); std::cout << "gate allocation failure positions=" << rejected << '\n';
}
} // namespace
int main(int argc,char **argv) {
    if (argc!=2) return 2;
    const std::string_view name=argv[1];
    if (name=="positive") positive(); else if (name=="defaults") defaults();
    else if (name=="stale") stale(); else if (name=="manifest") manifest();
    else if (name=="authorization") authorization(); else if (name=="prior") prior();
    else if (name=="cache") cache(); else if (name=="allocation") allocation(); else return 2;
}
