#include "sco/projection_session.hpp"
#include "fault_allocator.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace {
using namespace sco;
void check(bool value,const char * expression) {
    if (!value) { std::cerr << expression << '\n'; std::exit(1); }
}
#define CHECK(x) check((x),#x)
ProjectionFieldView snapshot(std::uint64_t id, std::string_view lifetime="life") {
    return {id,lifetime,Role::user,ProjectionFieldKind::immutable_snapshot,"payload","data",
        {"origin","domain","scope","schema","object","v1"},"contract",true,true};
}
ProjectionFieldView protected_field(std::uint64_t id, std::string_view lifetime="life") {
    return {id,lifetime,Role::user,ProjectionFieldKind::protected_field,"request","metadata",{}, {},false,false};
}
LocalProjectionPlan prepare(ProjectionSession & s, ProjectionMode mode=ProjectionMode::retain_new) {
    auto p=s.prepare("config-binding",mode);
    CHECK(p.ok());
    return std::move(p.plan);
}
void send(ProjectionSession & s,const LocalProjectionPlan & p) {
    CHECK(s.reserve_local(p).ok());
    CHECK(s.begin_local(p).ok());
}
void accept(ProjectionSession & s,const LocalProjectionPlan & p) {
    CHECK(s.finish_local(p,ProjectionOutcome::accepted,"accepted observation").ok());
}
LocalProjectionRebuild proof(const ProjectionSession & s) {
    const auto state=s.state();
    return {"life",state.h,state.f,state.v,state.attempt,"recovery-op","observed full",true,true};
}
void ownership() {
    static_assert(!std::is_copy_constructible_v<ProjectionSession> && !std::is_move_constructible_v<ProjectionSession>);
    std::string life="life";
    ProjectionSession s(life,{},true);
    std::string data(8192,'x'), meta="metadata", auth="auth", key="object";
    auto first=snapshot(1,life);
    first.payload=data; first.metadata=meta; first.authorization=auth; first.identity.object=key;
    CHECK(s.admit(std::span(&first,1)).ok());
    data[0]='y'; meta[0]='z'; auth[0]='q'; key[0]='k'; life[0]='z';
    CHECK(s.source_at(0)->payload==std::string(8192,'x'));
    CHECK(s.source_at(0)->lifetime=="life" && s.source_at(0)->metadata=="metadata" &&
        s.source_at(0)->authorization=="auth" && s.source_at(0)->identity.object=="object");
    CHECK(!s.source_at(1));
    auto second=*s.source_at(0); second.source_id=2;
    // The incoming view may refer to old source; copying must precede growth.
    CHECK(s.admit(std::span(&second,1)).ok());
    CHECK(s.batch_ends().size()==2 && s.batch_ends()[0]==1 && s.batch_ends()[1]==2);
    CHECK(s.source_at(1)->payload==s.source_at(0)->payload);
    const auto p=prepare(s,ProjectionMode::project_new);
    CHECK(p.dispositions==std::vector<ProjectionDisposition>({{1,0},{2,1}}));
    send(s,p); accept(s,p);
    CHECK(s.state().source_count==2 && s.state().committed_count==2 && s.state().f==2 && s.state().h==2);
}
void default_disabled() {
    ProjectionSession s("life");
    const std::array fields{snapshot(1),snapshot(2)};
    CHECK(s.admit(fields).ok());
    CHECK(s.prepare("b",ProjectionMode::project_new).status.error==ProjectionSessionError::disabled);
    const auto p=prepare(s);
    CHECK(p.dispositions==std::vector<ProjectionDisposition>({{1,0},{2,0}}));
    CHECK(s.committed().empty() && s.state().attempt==0);
}
void lifecycle() {
    ProjectionSession s("life",{},true);
    const std::array first{snapshot(1),protected_field(2)};
    CHECK(s.admit(first).ok());
    const auto p=prepare(s,ProjectionMode::project_new);
    CHECK(s.state().phase==ProjectionPhase::ready && s.state().attempt==0);
    CHECK(s.reserve_local(p).ok());
    CHECK(!s.reserve_local(p).ok() && !s.admit(first).ok());
    CHECK(s.cancel_local(p).ok() && s.state().attempt==1 && s.state().f==0);
    CHECK(!s.reserve_local(p).ok());
    const auto q=prepare(s,ProjectionMode::project_new);
    send(s,q); accept(s,q); accept(s,q);
    CHECK(s.state().f==1 && s.state().v==1 && s.state().attempt==2);
    const std::array second{snapshot(3),protected_field(4)};
    CHECK(s.admit(second).ok());
    const auto r=prepare(s,ProjectionMode::project_new);
    CHECK(r.dispositions[2].witness_source==1);
    send(s,r); accept(s,r);
    const std::array third{snapshot(5),protected_field(6)};
    CHECK(s.admit(third).ok());
    const auto t=prepare(s); // retain_new must not silently restore prior omissions
    CHECK(t.dispositions[2].witness_source==1 && t.dispositions[4].witness_source==0);
    send(s,t); accept(s,t);
    CHECK(s.state().f==3 && s.state().v==3 && s.committed().size()==6);
    CHECK(!s.finish_local(r,ProjectionOutcome::accepted,"accepted observation").ok());
}
void ambiguity() {
    ProjectionSession s("life",{},true);
    const std::array fields{snapshot(1),snapshot(2)};
    CHECK(s.admit(fields).ok());
    const auto p=prepare(s,ProjectionMode::project_new);
    send(s,p);
    CHECK(s.uncertain_local(p).ok() && s.uncertain_local(p).ok());
    CHECK(!s.cancel_local(p).ok() && !s.prepare("b").ok());
    CHECK(s.finish_local(p,ProjectionOutcome::not_sent,"definite no send").ok());
    CHECK(s.state().f==0 && s.state().h==1 && s.state().v==0 && s.committed().empty());
    CHECK(s.finish_local(p,ProjectionOutcome::not_sent,"definite no send").ok());
    CHECK(!s.finish_local(p,ProjectionOutcome::accepted,"definite no send").ok());
    CHECK(!s.finish_local(p,ProjectionOutcome::not_sent,"different").ok());
    const auto q=prepare(s,ProjectionMode::project_new);
    send(s,q); CHECK(s.uncertain_local(q).ok()); accept(s,q);
    CHECK(s.state().v==1 && s.committed()[1].witness_source==1);
}
void recovery() {
    ProjectionSession s("life",{},true);
    const std::array fields{snapshot(1),snapshot(2)};
    CHECK(s.admit(fields).ok());
    const auto p=prepare(s,ProjectionMode::project_new);
    send(s,p); accept(s,p);
    const std::array next{snapshot(3)};
    CHECK(s.admit(next).ok());
    const auto q=prepare(s,ProjectionMode::project_new);
    send(s,q); s.invalidate();
    CHECK(!s.finish_local(q,ProjectionOutcome::accepted,"accepted observation").ok());
    CHECK(s.state().phase==ProjectionPhase::blocked && s.committed()[1].witness_source==1);
    auto old=proof(s); s.invalidate();
    CHECK(!s.recover_local(old).ok());
    auto r=proof(s); r.fenced=false; CHECK(!s.recover_local(r).ok());
    r=proof(s); r.operation={}; CHECK(!s.recover_local(r).ok());
    r=proof(s); CHECK(s.recover_local(r).ok());
    CHECK(s.state().f==2 && s.state().h==2 && s.state().v==2 && !s.state().projection_enabled);
    CHECK(s.committed()[1].witness_source==0 && s.committed()[2].witness_source==0);
    CHECK(!s.recover_local(r).ok());
    const auto f=snapshot(4); CHECK(s.admit(std::span(&f,1)).ok());
    CHECK(!s.prepare("b",ProjectionMode::project_new).ok());
    send(s,prepare(s)); // reserved exact plan is held internally
    s.invalidate(); CHECK(s.recover_local(proof(s)).ok());
    CHECK(s.state().f==3 && s.committed().size()==4);
}
void stale() {
    ProjectionSession s("life",{},true), other("other",{},true);
    const auto f=snapshot(1), g=snapshot(1,"other");
    CHECK(s.admit(std::span(&f,1)).ok() && other.admit(std::span(&g,1)).ok());
    const auto p=prepare(s);
    CHECK(!other.reserve_local(p).ok());
    auto changed=p; changed.dispositions[0].witness_source=1; CHECK(!s.reserve_local(changed).ok());
    changed=p; changed.binding.clear(); CHECK(!s.reserve_local(changed).ok());
    changed=p; changed.mode=static_cast<ProjectionMode>(99); CHECK(!s.reserve_local(changed).ok());
    const auto h=snapshot(2); CHECK(s.admit(std::span(&h,1)).ok());
    CHECK(!s.reserve_local(p).ok());
    const auto q=prepare(s,ProjectionMode::project_new); CHECK(s.reserve_local(q).ok());
    changed=q; changed.binding="different"; CHECK(!s.begin_local(changed).ok());
    CHECK(s.begin_local(q).ok()); CHECK(!s.finish_local(changed,ProjectionOutcome::accepted,"test").ok());
    CHECK(!s.finish_local(q,static_cast<ProjectionOutcome>(99),"test").ok());
    accept(s,q);
}
void limits() {
    bool threw=false;
    try { ProjectionSession invalid(""); } catch (const std::invalid_argument &) { threw=true; }
    CHECK(threw);
    ProjectionSession s("life",{2,128,64});
    auto f=protected_field(1);
    CHECK(s.admit(std::span(&f,1)).ok());
    const auto before=s.state();
    CHECK(!s.admit({}).ok() && !s.admit(std::span(&f,1)).ok());
    f.source_id=2; f.payload=std::string_view("invalid",7); f.lifetime="other";
    CHECK(!s.admit(std::span(&f,1)).ok());
    CHECK(s.state()==before && s.batch_ends().size()==1);
    f=protected_field(2); std::string large(128,'x'); f.payload=large;
    CHECK(!s.admit(std::span(&f,1)).ok());
    f=protected_field(2); CHECK(s.admit(std::span(&f,1)).ok());
    f=protected_field(3); CHECK(!s.admit(std::span(&f,1)).ok());
    CHECK(s.state().source_count==2 && s.state().h==2);
    CHECK(!s.prepare(std::string(max_projection_binding_bytes+1,'x')).ok());
    ProjectionSession batch("life");
    std::vector<ProjectionFieldView> fields;
    for (std::uint64_t i=1;i<=257;++i) fields.push_back(protected_field(i));
    CHECK(!batch.admit(fields).ok() && batch.state().source_count==0);
}
void conflict() {
    ProjectionSession s("life",{},true);
    std::array fields{snapshot(1),snapshot(2)}; fields[1].payload="conflict";
    CHECK(s.admit(fields).ok());
    auto p=s.prepare("config-binding",ProjectionMode::project_new);
    CHECK(p.status.error==ProjectionSessionError::plan_rejected && p.status.planner_error==ProjectionError::identity_conflict);
    CHECK(s.source_at(1)->payload=="conflict");
    const auto full=prepare(s); CHECK(full.dispositions[1].witness_source==0);
    send(s,full); accept(s,full);
    ProjectionSession t("life",{},true);
    fields[1]=snapshot(2); CHECK(t.admit(fields).ok());
    const auto q=prepare(t,ProjectionMode::project_new); send(t,q); accept(t,q);
    auto f=snapshot(3); f.payload="conflict"; CHECK(t.admit(std::span(&f,1)).ok());
    CHECK(!t.prepare("b").ok()); // cannot silently continue stale projected prefix
    t.invalidate(); CHECK(t.recover_local(proof(t)).ok()); CHECK(t.committed()[1].witness_source==0);
}
void allocation() {
    // Inject persistent ordinary allocation failure at each successive position.
    std::size_t failures=0;
    const std::string long_text(512,'x');
    for (std::size_t i=0;i<64;++i) {
        ProjectionSession s("life",{},true);
        auto a=snapshot(1); a.payload=long_text;
        CHECK(s.admit(std::span(&a,1)).ok());
        auto b=a; b.source_id=2; b.metadata=long_text; b.authorization=long_text;
        const auto before=s.state();
        fault::arm(i); const auto result=s.admit(std::span(&b,1)); fault::disarm();
        if (result.ok()) { CHECK(s.state().source_count==2); break; }
        ++failures;
        CHECK(result.error==ProjectionSessionError::allocation_failure && s.state()==before && s.batch_ends().size()==1);
        CHECK(s.source_at(0)->payload==long_text && !s.source_at(1));
    }
    CHECK(failures>0 && failures<64);
    bool reserved=false;
    for (std::size_t i=0;i<16;++i) {
        ProjectionSession s("life",{},true);
        const std::array fields{snapshot(1),snapshot(2)}; CHECK(s.admit(fields).ok());
        const auto p=prepare(s,ProjectionMode::project_new); const auto before=s.state();
        fault::arm(i); const auto r=s.reserve_local(p); fault::disarm();
        if (r.ok()) { CHECK(s.state().phase==ProjectionPhase::reserved); reserved=true; break; }
        ++failures; CHECK(s.state()==before);
        CHECK(r.error==ProjectionSessionError::allocation_failure ||
            (r.error==ProjectionSessionError::plan_rejected && r.planner_error==ProjectionError::allocation_failure));
    }
    CHECK(reserved);
    ProjectionSession s("life",{},true);
    const std::array fields{snapshot(1),snapshot(2)}; CHECK(s.admit(fields).ok());
    const auto p=prepare(s,ProjectionMode::project_new); send(s,p);
    const auto before=s.state();
    for (std::size_t i=0;i<16;++i) {
        fault::arm(i); const auto r=s.finish_local(p,ProjectionOutcome::accepted,long_text); fault::disarm();
        if (r.ok()) break;
        ++failures; CHECK(s.state()==before && s.committed().empty());
    }
    CHECK(s.state().f==1 && s.committed()[1].witness_source==1);
    s.invalidate(); const auto blocked=s.state();
    fault::arm(0); const auto r=s.recover_local(proof(s)); fault::disarm();
    CHECK(!r.ok() && s.state()==blocked && s.committed()[1].witness_source==1);
    CHECK(s.recover_local(proof(s)).ok());
    std::cout << "ordinary allocation failure positions=" << failures+1 << '\n';
}
void trace() {
    // Fixed local test protocol, deliberately not an inference/transport API.
    auto session=std::make_unique<ProjectionSession>("life");
    LocalProjectionPlan p;
    std::string op;
    while (std::cin >> op) {
        bool ok=false;
        if (op=="reset") { session=std::make_unique<ProjectionSession>("life"); p={}; ok=true; }
        else if (op=="admit") { const auto f=protected_field(session->state().h+1); ok=session->admit(std::span(&f,1)).ok(); }
        else if (op=="prepare") { auto r=session->prepare("binding"); ok=r.ok(); if (ok) p=std::move(r.plan); }
        else if (op=="reserve") ok=session->reserve_local(p).ok();
        else if (op=="cancel") ok=session->cancel_local(p).ok();
        else if (op=="begin") ok=session->begin_local(p).ok();
        else if (op=="uncertain") ok=session->uncertain_local(p).ok();
        else if (op=="accepted") ok=session->finish_local(p,ProjectionOutcome::accepted,"evidence").ok();
        else if (op=="not_sent") ok=session->finish_local(p,ProjectionOutcome::not_sent,"evidence").ok();
        else if (op=="invalidate") { session->invalidate(); ok=true; }
        else if (op=="recover") ok=session->recover_local(proof(*session)).ok();
        else std::exit(2);
        const auto s=session->state();
        std::cout << ok << ' ' << static_cast<unsigned>(s.phase) << ' ' << s.h << ' ' << s.f << ' ' << s.v << ' ' << s.attempt
                  << ' ' << s.source_count << ' ' << s.committed_count << '\n';
    }
}
} // namespace
int main(int argc,char **argv) {
    if (argc!=2) return 2;
    const std::string_view name=argv[1];
    if (name=="ownership") ownership();
    else if (name=="default_disabled") default_disabled();
    else if (name=="lifecycle") lifecycle();
    else if (name=="ambiguity") ambiguity();
    else if (name=="recovery") recovery();
    else if (name=="stale") stale();
    else if (name=="limits") limits();
    else if (name=="conflict") conflict();
    else if (name=="allocation") allocation();
    else if (name=="trace") trace();
    else return 2;
}
