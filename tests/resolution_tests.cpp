#include "sco/resolution.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <map>
#include <random>
#include <thread>

namespace {
using namespace sco;
void check(bool ok, const char * expr) {
    if (!ok) { std::cerr << expr << '\n'; std::exit(1); }
}
#define CHECK(x) check((x), #x)
MessageView msg(std::uint64_t id, std::string_view text, Role role = Role::user) {
    return {id, role, text, MessageKind::plain_text};
}
SemanticRecord rec(std::uint64_t id, std::uint64_t source, std::size_t len = 1,
                   RecordKind kind = RecordKind::constraint) {
    return {id, source, 0, len, kind};
}
SlotDeclaration assertion(std::uint64_t id, std::uint64_t scope = 1, std::uint64_t k = 1) {
    return {id, {scope,k}, UpdateKind::assertion, 0};
}
SlotDeclaration replacement(std::uint64_t id, std::uint64_t previous,
                            std::uint64_t scope = 1, std::uint64_t k = 1) {
    return {id, {scope,k}, UpdateKind::replacement, previous};
}
ResolutionResult run(const History & h, std::span<const SlotDeclaration> d, ResolutionLimits l = {}) {
    return resolve_slots(h, h.revision(), d, l);
}
void sample(History & h) {
    CHECK(h.append(std::array{msg(1,"a"),msg(2,"b"),msg(3,"a"),msg(4,"c")}).ok());
    CHECK(h.annotate(std::array{rec(1,1),rec(2,2),rec(3,3),rec(4,4)}).ok());
}
void empty() {
    History h;
    CHECK(run(h,{}).ok() && run(h,{}).slots.empty());
    sample(h);
    CHECK(run(h,{}).ok() && run(h,{}).slots.empty());
    History invalid({Limits{},0});
    CHECK(run(invalid,{}).error == ResolutionError::invalid_history);
}
void conflict() {
    History h; sample(h);
    const auto r = run(h,std::array{assertion(1),assertion(2),assertion(3)});
    CHECK(r.ok() && r.slots.size()==1 && r.slots[0].multiple_values);
    CHECK((r.slots[0].active_records == std::vector<std::uint64_t>{1,2,3}));
    CHECK(r.slots[0].replacements.empty() && h.records().size()==4 && h.messages().size()==4);
}
void repeat() {
    History h; sample(h);
    const auto r=run(h,std::array{assertion(1),assertion(3)});
    CHECK(r.ok() && r.slots.size()==1 && !r.slots[0].multiple_values);
    CHECK((r.slots[0].active_records==std::vector<std::uint64_t>{1,3}));
}
void chain() {
    History h; sample(h);
    const auto r=run(h,std::array{assertion(1),replacement(2,1),replacement(3,2),assertion(4)});
    CHECK(r.ok() && r.slots.size()==1 && r.slots[0].multiple_values);
    CHECK((r.slots[0].active_records==std::vector<std::uint64_t>{3,4}));
    CHECK((r.slots[0].replacements==std::vector<ReplacementEdge>{{1,2},{2,3}}));
    const auto partial=run(h,std::array{assertion(1),assertion(2),replacement(3,1)});
    CHECK(partial.ok() && partial.slots[0].multiple_values);
    CHECK((partial.slots[0].active_records==std::vector<std::uint64_t>{2,3}));
}
void chronology() {
    History h;
    CHECK(h.append(std::array{msg(1,"a"),msg(2,"b")}).ok());
    CHECK(h.annotate(std::array{rec(1,2),rec(2,1)}).ok());
    const auto r=run(h,std::array{replacement(1,2),assertion(2)});
    CHECK(r.ok() && r.slots[0].active_records==std::vector<std::uint64_t>{1});
    CHECK(run(h,std::array{assertion(1),replacement(2,1)}).error==ResolutionError::invalid_replacement);
}
void isolation() {
    History h;
    CHECK(h.append(std::array{msg(1,"a"),msg(2,"b",Role::assistant),msg(3,"c"),msg(4,"d"),msg(5,"e")}).ok());
    CHECK(h.annotate(std::array{rec(1,1),rec(2,2),rec(3,3,1,RecordKind::fact),rec(4,4),rec(5,5)}).ok());
    const auto r=run(h,std::array{assertion(1),assertion(2),assertion(3),assertion(4,2),assertion(5,1,2)});
    CHECK(r.ok() && r.slots.size()==5);
    for (const auto & s:r.slots) CHECK(!s.multiple_values && s.active_records.size()==1);
    CHECK(run(h,std::array{assertion(1),replacement(2,1)}).error==ResolutionError::invalid_replacement);
    CHECK(run(h,std::array{assertion(1),replacement(3,1)}).error==ResolutionError::invalid_replacement);
    CHECK(run(h,std::array{assertion(1),replacement(4,1,2)}).error==ResolutionError::invalid_replacement);
    CHECK(run(h,std::array{assertion(1),replacement(5,1,1,2)}).error==ResolutionError::invalid_replacement);
}
void same_source() {
    History h;
    CHECK(h.append(std::array{msg(1,"a")}).ok());
    CHECK(h.annotate(std::array{rec(1,1),rec(2,1)}).ok());
    CHECK(run(h,std::array{assertion(1),replacement(2,1)}).error==ResolutionError::invalid_replacement);
    CHECK(run(h,std::array{assertion(1),assertion(2)}).ok());
}
void inactive() {
    History h; sample(h);
    const auto r=run(h,std::array{assertion(1),replacement(2,1),replacement(3,1)});
    CHECK(r.error==ResolutionError::invalid_replacement && r.error_index==2 && r.slots.empty());
    CHECK(run(h,std::array{replacement(2,1)}).error==ResolutionError::invalid_replacement);
}
void unknown() {
    History h; sample(h);
    CHECK(run(h,std::array{assertion(99)}).error==ResolutionError::unknown_record);
    CHECK(h.annotate(std::array{rec(5,1,1,RecordKind::unknown),rec(6,1,1,RecordKind::request),rec(7,1,1,RecordKind::observation)}).ok());
    for (const auto id:std::array<std::uint64_t,3>{5,6,7}) CHECK(run(h,std::array{assertion(id)}).error==ResolutionError::unsupported_kind);
}
void invalid() {
    History h; sample(h);
    for (auto d:std::array{assertion(0),assertion(1,0),assertion(1,1,0),replacement(1,1),replacement(1,0),
        SlotDeclaration{1,{1,1},UpdateKind::assertion,2},SlotDeclaration{1,{1,1},static_cast<UpdateKind>(99),0}}) {
        const auto r=run(h,std::array{d});
        CHECK(r.error==ResolutionError::invalid_declaration && r.error_index==0 && r.slots.empty());
    }
}
void duplicate() {
    History h; sample(h);
    const auto r=run(h,std::array{assertion(1),assertion(1,2)});
    CHECK(r.error==ResolutionError::duplicate_record && r.error_index==1 && r.slots.empty());
}
void limits() {
    History h; sample(h);
    CHECK(run(h,{},ResolutionLimits{0,1}).error==ResolutionError::invalid_limits);
    CHECK(run(h,{},ResolutionLimits{1,0}).error==ResolutionError::invalid_limits);
    CHECK(run(h,{},ResolutionLimits{max_supported_records+1,1}).error==ResolutionError::invalid_limits);
    CHECK(run(h,{},ResolutionLimits{1,max_supported_comparison_bytes+1}).error==ResolutionError::invalid_limits);
    CHECK(run(h,std::array{assertion(1),assertion(2)},ResolutionLimits{1,1}).error==ResolutionError::declaration_limit);
}
void budget() {
    History h;
    CHECK(h.append(std::array{msg(1,"abc"),msg(2,"abc"),msg(3,"abc")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,3),rec(2,2,3),rec(3,3,3)}).ok());
    const std::array d{assertion(1),assertion(2),assertion(3)};
    const auto r=run(h,d,{3,5});
    CHECK(r.error==ResolutionError::comparison_limit && r.comparison_bytes==3 && r.error_index==2 && r.slots.empty());
    const auto exact=run(h,d,{3,6});
    CHECK(exact.ok() && exact.comparison_bytes==6);
}
void stale() {
    History h; sample(h);
    const auto revision=h.revision();
    CHECK(h.append(std::array{msg(5,"z")}).ok());
    const auto r=resolve_slots(h,revision,std::array{assertion(1)});
    CHECK(r.error==ResolutionError::stale_revision && r.revision==h.revision() && r.slots.empty());
}
void atomic() {
    History h; sample(h);
    const auto rev=h.revision();
    const auto r=run(h,std::array{assertion(1),replacement(2,99,2)});
    CHECK(!r.ok() && r.slots.empty() && h.revision()==rev && h.records().size()==4 && h.messages().size()==4);
    CHECK(h.record_text(1)=="a" && h.record_text(2)=="b");
}
void oracle() {
    std::mt19937 gen(20261224U);
    for (unsigned trial=0;trial<250;++trial) {
        History h;
        std::vector<SlotDeclaration> ds;
        struct Model { std::map<std::uint64_t,char> active; std::vector<ReplacementEdge> edges; };
        std::map<std::uint64_t,Model> expected;
        for (std::uint64_t i=1;i<=40;++i) {
            const auto scope=static_cast<std::uint64_t>(gen()%4U)+1;
            const auto value=static_cast<char>('a'+gen()%4U);
            const std::string text(1,value);
            CHECK(h.append(std::array{msg(i,text)}).ok());
            CHECK(h.annotate(std::array{rec(i,i)}).ok());
            auto & model=expected[scope];
            if (!model.active.empty() && gen()%2U==0) {
                const auto previous=model.active.begin()->first;
                model.active.erase(previous);
                model.edges.push_back({previous,i});
                ds.push_back(replacement(i,previous,scope));
            } else ds.push_back(assertion(i,scope));
            model.active.emplace(i,value);
        }
        std::shuffle(ds.begin(),ds.end(),gen);
        const auto r=run(h,ds);
        CHECK(r.ok() && r.slots.size()==expected.size());
        std::size_t j=0;
        for (const auto & [scope, model]:expected) {
            const auto & s=r.slots[j++];
            CHECK(s.slot.scope_id==scope && s.replacements==model.edges);
            std::vector<std::uint64_t> ids;
            bool multiple=false;
            for (const auto & [id,value]:model.active) {
                ids.push_back(id);
                if (value!=model.active.begin()->second) multiple=true;
            }
            CHECK(s.active_records==ids && s.multiple_values==multiple);
        }
        std::reverse(ds.begin(),ds.end());
        const auto replay=run(h,ds);
        CHECK(replay.ok() && replay.slots==r.slots && replay.comparison_bytes==r.comparison_bytes);
    }
}
void concurrent() {
    History h; sample(h);
    const std::array d{assertion(1),replacement(2,1),assertion(3)};
    const auto baseline=run(h,d);
    CHECK(baseline.ok());
    std::array<std::thread,8> threads;
    for(auto & t:threads) t=std::thread([&]{for(unsigned i=0;i<100;++i){const auto r=run(h,d);CHECK(r.ok() && r.slots==baseline.slots && r.comparison_bytes==baseline.comparison_bytes);}});
    for(auto & t:threads) t.join();
}
} // namespace
int main(int argc,char ** argv) {
    if(argc!=2) return 2;
    const std::string_view name(argv[1]);
#define CASE(n) if(name==#n){n();return 0;}
    CASE(empty) CASE(conflict) CASE(repeat) CASE(chain) CASE(chronology) CASE(isolation)
    CASE(same_source) CASE(inactive) CASE(unknown) CASE(invalid) CASE(duplicate) CASE(limits)
    CASE(budget) CASE(stale) CASE(atomic) CASE(oracle) CASE(concurrent)
#undef CASE
    return 2;
}
