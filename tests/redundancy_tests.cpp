#include "sco/redundancy.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <thread>
#include <tuple>

namespace {
using namespace sco;
void check(bool ok, const char * expr) {
    if (!ok) { std::cerr << expr << '\n'; std::exit(1); }
}
#define CHECK(x) check((x), #x)
MessageView msg(std::uint64_t id, std::string_view text, Role role = Role::user) {
    return {id, role, text, MessageKind::plain_text};
}
SemanticRecord rec(std::uint64_t id, std::uint64_t source, std::size_t len,
                   RecordKind kind = RecordKind::constraint, std::size_t begin = 0) {
    return {id, source, begin, begin + len, kind};
}
void empty() {
    History h;
    const auto r = detect_repetition(h);
    CHECK(r.ok() && r.groups.empty() && r.revision == 0 && r.comparison_bytes == 0);
    History invalid({Limits{}, 0});
    CHECK(detect_repetition(invalid).error == RedundancyError::invalid_history);
}
void exact() {
    History h;
    CHECK(h.append(std::array{msg(1,"Use Python"),msg(2,"Use Python"),msg(3,"Use Python")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,10),rec(2,2,10),rec(3,3,10)}).ok());
    const auto r = detect_repetition(h);
    CHECK(r.ok() && r.groups.size() == 1 && r.revision == h.revision());
    CHECK((r.groups[0].record_ids == std::vector<std::uint64_t>{1,2,3}));
    CHECK(h.messages().size() == 3 && h.records().size() == 3 && h.revision() == 2);
}
void roles() {
    History h;
    CHECK(h.append(std::array{msg(1,"x",Role::system),msg(2,"x",Role::developer),msg(3,"x"),msg(4,"x",Role::assistant),msg(5,"x")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,1),rec(2,2,1),rec(3,3,1),rec(4,4,1),rec(5,5,1)}).ok());
    const auto r = detect_repetition(h);
    CHECK(r.ok() && r.groups.size() == 1 && r.groups[0].role == Role::user);
    CHECK((r.groups[0].record_ids == std::vector<std::uint64_t>{3,5}));
}
void kinds() {
    History h;
    CHECK(h.append(std::array{msg(1,"x"),msg(2,"x"),msg(3,"x")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,1,RecordKind::fact),rec(2,2,1),rec(3,3,1)}).ok());
    const auto r = detect_repetition(h);
    CHECK(r.ok() && r.groups.size() == 1 && r.groups[0].kind == RecordKind::constraint);
    CHECK((r.groups[0].record_ids == std::vector<std::uint64_t>{2,3}));
}
void unknown() {
    History h;
    CHECK(h.append(std::array{msg(1,"x"),msg(2,"x")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,1,RecordKind::unknown),rec(2,2,1,RecordKind::unknown)}).ok());
    CHECK(detect_repetition(h).ok() && detect_repetition(h).groups.empty());
}
void same_source() {
    History h;
    CHECK(h.append(std::array{msg(1,"xx")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,1),rec(2,1,1,RecordKind::constraint,1)}).ok());
    CHECK(detect_repetition(h).ok() && detect_repetition(h).groups.empty());
    CHECK(h.append(std::array{msg(2,"x")}).ok());
    CHECK(h.annotate(std::array{rec(3,2,1)}).ok());
    const auto r = detect_repetition(h);
    CHECK(r.ok() && r.groups.size() == 1);
    CHECK((r.groups[0].record_ids == std::vector<std::uint64_t>{1,2,3}));
}
void chronology() {
    History h;
    CHECK(h.append(std::array{msg(1,"x"),msg(3,"x"),msg(7,"x")}).ok());
    CHECK(h.annotate(std::array{rec(4,7,1),rec(5,1,1),rec(9,3,1)}).ok());
    auto r = detect_repetition(h);
    CHECK(r.ok() && r.groups.size() == 1);
    CHECK((r.groups[0].record_ids == std::vector<std::uint64_t>{5,9,4}));
    CHECK(h.append(std::array{msg(8,"x")}).ok());
    CHECK(r.revision != h.revision() && r.groups[0].record_ids.size() == 3);
}
void bytes() {
    History h;
    CHECK(h.append(std::array{msg(1,"caf\xC3\xA9"),msg(2,"caf\xC3\xA9"),msg(3,"cafe\xCC\x81"),msg(4,"Caf\xC3\xA9"),msg(5,"caf\xC3\xA9 ")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,5),rec(2,2,5),rec(3,3,6),rec(4,4,5),rec(5,5,6)}).ok());
    const auto r = detect_repetition(h);
    CHECK(r.ok() && r.groups.size() == 1);
    CHECK((r.groups[0].record_ids == std::vector<std::uint64_t>{1,2}));
}
void correction() {
    History h;
    CHECK(h.append(std::array{msg(1,"Use Python"),msg(2,"Use Rust instead"),msg(3,"Use Python"),msg(4,"Do not use Python")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,10),rec(2,2,16),rec(3,3,10),rec(4,4,17)}).ok());
    const auto r = detect_repetition(h);
    CHECK(r.ok() && r.groups.size() == 1 && h.messages().size() == 4);
    CHECK((r.groups[0].record_ids == std::vector<std::uint64_t>{1,3}));
    CHECK(h.find_source(2)->text == "Use Rust instead");
}
void limits() {
    History h;
    CHECK(h.append(std::array{msg(1,"x"),msg(2,"x")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,1),rec(2,2,1)}).ok());
    CHECK(detect_repetition(h,{0,1}).error == RedundancyError::invalid_limits);
    CHECK(detect_repetition(h,{max_supported_records+1,1}).error == RedundancyError::invalid_limits);
    CHECK(detect_repetition(h,{2,0}).error == RedundancyError::invalid_limits);
    CHECK(detect_repetition(h,{2,max_supported_comparison_bytes+1}).error == RedundancyError::invalid_limits);
    CHECK(detect_repetition(h,{1,100}).error == RedundancyError::record_limit);
    CHECK(detect_repetition(h,{2,100}).ok());
}
void budget() {
    History h;
    CHECK(h.append(std::array{msg(1,"abcd"),msg(2,"abcd"),msg(3,"zzzz"),msg(4,"zzzz")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,4),rec(2,2,4),rec(3,3,4),rec(4,4,4)}).ok());
    const auto full = detect_repetition(h);
    CHECK(full.ok() && full.groups.size() == 2 && full.comparison_bytes > 4);
    const auto low = detect_repetition(h,{4,full.comparison_bytes-1});
    CHECK(low.error == RedundancyError::comparison_limit && low.groups.empty());
    CHECK(low.comparison_bytes <= full.comparison_bytes-1 && h.revision() == 2);
    CHECK(detect_repetition(h,{4,full.comparison_bytes}).ok());
}
void repeatability() {
    History h;
    CHECK(h.append(std::array{msg(1,"z"),msg(2,"a"),msg(3,"z"),msg(4,"a")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,1),rec(2,2,1),rec(3,3,1),rec(4,4,1)}).ok());
    const auto a = detect_repetition(h), b = detect_repetition(h);
    CHECK(a.ok() && b.ok() && a.groups == b.groups && a.comparison_bytes == b.comparison_bytes);
    CHECK(a.groups.size() == 2 && a.groups[0].record_ids[0] == 2 && a.groups[1].record_ids[0] == 1);
}
void oracle() {
    std::mt19937 gen(741U);
    for (unsigned trial=0; trial<250; ++trial) {
        History h;
        using Key = std::tuple<Role,RecordKind,std::string>;
        std::map<Key,std::vector<std::pair<std::uint64_t,std::uint64_t>>> expected;
        std::uint64_t rid=0;
        for (std::uint64_t i=1;i<=30;++i) {
            const auto role = static_cast<Role>(gen()%4U);
            const std::string text(1,static_cast<char>('a'+gen()%5U));
            CHECK(h.append(std::array{msg(i,text,role)}).ok());
            for (unsigned j=0;j<2;++j) {
                const auto kind=static_cast<RecordKind>(gen()%6U);
                ++rid;
                CHECK(h.annotate(std::array{rec(rid,i,1,kind)}).ok());
                if (kind!=RecordKind::unknown) expected[{role,kind,text}].emplace_back(i,rid);
            }
        }
        std::vector<RepetitionGroup> groups;
        for (const auto & [key, rows] : expected) {
            std::set<std::uint64_t> sources;
            RepetitionGroup group{std::get<0>(key),std::get<1>(key),{}};
            for (const auto & [source, id] : rows) { sources.insert(source); group.record_ids.push_back(id); }
            if (sources.size()>1) groups.push_back(std::move(group));
        }
        const auto result=detect_repetition(h);
        CHECK(result.ok() && result.groups==groups);
    }
}
void concurrent() {
    History h;
    CHECK(h.append(std::array{msg(1,"x"),msg(2,"x")}).ok());
    CHECK(h.annotate(std::array{rec(1,1,1),rec(2,2,1)}).ok());
    const auto baseline=detect_repetition(h);
    CHECK(baseline.ok() && baseline.groups.size()==1);
    std::array<std::thread,8> threads;
    for (auto & thread: threads) thread=std::thread([&]{for(unsigned i=0;i<100;++i){const auto r=detect_repetition(h); CHECK(r.ok() && r.groups==baseline.groups);}});
    for (auto & thread: threads) thread.join();
}
}
int main(int argc, char ** argv) {
    if (argc!=2) return 2;
    const std::string_view name(argv[1]);
#define CASE(n) if (name==#n) {n();return 0;}
    CASE(empty) CASE(exact) CASE(roles) CASE(kinds) CASE(unknown) CASE(same_source) CASE(chronology)
    CASE(bytes) CASE(correction) CASE(limits) CASE(budget) CASE(repeatability) CASE(oracle) CASE(concurrent)
#undef CASE
    return 2;
}
