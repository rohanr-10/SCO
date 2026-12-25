// Authored development fixtures only. No external text-to-grant interface.
#include <sco/verification.hpp>
#include <charconv>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace sco;
using namespace std::literals;
struct Line { Role role; std::string_view text; };
struct Fact { std::uint64_t source, scope, slot, replaces = 0; RecordKind kind = RecordKind::fact; };
struct Checkpoint {
    std::size_t end;
    std::string_view answer;
    std::vector<OmissionGrant> grants;
    std::vector<SourceDependency> dependencies;
    std::vector<std::uint64_t> pins;
};
struct Episode {
    std::string_view name;
    std::vector<Line> lines;
    std::vector<Fact> facts;
    std::vector<Checkpoint> checkpoints;
};
constexpr auto U = Role::user;
constexpr auto A = Role::assistant;
constexpr auto S = Role::system;
constexpr auto repeat = OmissionReason::exact_active_repeat;
constexpr auto replace = OmissionReason::explicit_replacement;
constexpr auto instruction = "Answer the final question with only the requested short value. If the value is not stated, answer unknown."sv;
constexpr auto database = "The database selected for Atlas is SQLite."sv;
constexpr auto theme = "My preferred editor theme is dark mode."sv;
const std::vector<Episode> & episodes() {
    static const std::vector<Episode> data{
        {"repeat", {{S,instruction},{U,database},{U,database},{A,"I have recorded the project details."},
            {U,"Which project are we discussing? Reply with the project name only."}, {A,"Atlas"},
            {U,"Was the information about a database or a programming language? Reply with database or language."}, {A,"database"},
            {U,"Which database is selected for Atlas? Reply with the database name only."}},
            {{2,1,1},{3,1,1}}, {{5,"Atlas",{},{},{2,3}}, {7,"database",{{2,3,repeat}},{},{3}}, {9,"SQLite",{{2,3,repeat}},{},{3}}}},
        {"update", {{S,instruction},{U,"The Atlas project database is PostgreSQL."},
            {U,"The Atlas project database is now SQLite."},{A,"The change is recorded."},
            {U,"Which project did I update? Reply with its name only."},{A,"Atlas"},
            {U,"What is the current Atlas database? Reply with its name only."},{A,"SQLite"},
            {U,"What database did Atlas use before the change? Reply with its name only."}},
            {{2,1,1},{3,1,1,2}}, {{5,"Atlas",{},{},{2,3}}, {7,"SQLite",{{2,3,replace}},{},{3}}, {9,"PostgreSQL",{},{},{2,3}}}},
        {"scope", {{S,instruction},{U,database},{U,"The database selected for Orion is PostgreSQL."},
            {A,"I have kept the two projects separate."},{U,"Which database belongs to Orion? Reply with its name only."},{A,"PostgreSQL"},
            {U,"Which database belongs to Atlas? Reply with its name only."},{A,"SQLite"},
            {U,"Do both projects have the same database? Reply yes or no."}},
            {{2,1,1},{3,2,1}}, {{5,"PostgreSQL",{},{},{2,3}}, {7,"SQLite",{},{},{2,3}}, {9,"no",{},{},{2,3}}}},
        {"history", {{S,instruction},{U,database},{U,database},{A,"I have recorded both messages."},
            {U,"Which project is named in those messages? Reply with its name only."},{A,"Atlas"},
            {U,"Which database did I name? Reply with its name only."},{A,"SQLite"},
            {U,"How many times did I state the database selection in separate user messages before this question? Reply with the number only."}},
            {{2,1,1},{3,1,1}}, {{5,"Atlas",{},{},{2,3}}, {7,"SQLite",{},{},{2,3}}, {9,"2",{},{},{2,3}}}},
        {"dependency", {{S,instruction},{U,theme},{U,theme},{A,"I recorded the two statements separately, as requested by their repetition."},
            {U,"Is my preference about an editor or a database? Reply editor or database."},{A,"editor"},
            {U,"Did I state the preference twice? Reply yes or no."},{A,"yes"},
            {U,"Use my first preference statement specifically. Which theme was it? Reply dark mode or light mode."}},
            {{2,1,1,0,RecordKind::preference},{3,1,1,0,RecordKind::preference}}, {{5,"editor",{},{},{2,3}}, {7,"yes",{},{{7,2},{7,3}},{2,3}}, {9,"dark mode",{},{{9,2}},{3}}}},
        {"ordinary", {{S,instruction},{U,"The workshop is scheduled for Tuesday."},{U,"The workshop venue is Cedar Hall."},
            {A,"I have noted the schedule and venue."},{U,"Which day is the workshop? Reply with the day only."},{A,"Tuesday"},
            {U,"Where is the workshop? Reply with the venue only."},{A,"Cedar Hall"},
            {U,"What is the workshop budget? Reply with the amount or unknown."}},
            {{2,1,1},{3,1,2}}, {{5,"Tuesday",{},{},{2,3}}, {7,"Cedar Hall",{},{},{2,3}}, {9,"unknown",{},{},{2,3}}}}
    };
    return data;
}
void require(bool ok) { if (!ok) throw std::runtime_error("replay fixture contract failed"); }
std::size_t number(std::string_view s) {
    std::size_t n = 0;
    const auto r = std::from_chars(s.data(),s.data()+s.size(),n);
    require(r.ec == std::errc{} && r.ptr == s.data()+s.size() && n <= 1'048'576);
    return n;
}
void write_string(std::string_view s) {
    std::cout << '"';
    for (const char ch : s) {
        if (ch == '"' || ch == '\\') std::cout << '\\' << ch;
        else if (ch == '\n') std::cout << "\\n";
        else if (static_cast<unsigned char>(ch) < 32U) throw std::runtime_error("unsupported fixture byte");
        else std::cout << ch;
    }
    std::cout << '"';
}
std::string_view role(Role r) {
    switch (r) { case S: return "system"; case A: return "assistant"; case U: return "user"; default: throw std::runtime_error("unsupported fixture role"); }
}
template<class T, class F> void array(std::span<const T> xs, F write) {
    std::cout << '[';
    bool first = true;
    for (const auto & x : xs) { if (!first) std::cout << ','; first = false; write(x); }
    std::cout << ']';
}
void messages(std::span<const Message> ms) {
    array(ms,[](const Message & m){
        std::cout << "{\"id\":" << m.source_id << ",\"role\":"; write_string(role(m.role));
        std::cout << ",\"kind\":\"plain_text\",\"content\":"; write_string(std::string_view(m.text)); std::cout << '}';
    });
}
void grants(std::span<const OmissionGrant> gs) {
    array(gs,[](const OmissionGrant & g){std::cout << '[' << g.omit_record << ',' << g.witness_record << ',' << static_cast<unsigned>(g.reason) << ']';});
}
const Episode & lookup(std::string_view name) {
    for (const auto & e : episodes()) if (e.name == name) return e;
    throw std::runtime_error("unknown episode");
}
void run(const Episode & ep, std::size_t checkpoint, bool assess, std::size_t full_n, std::size_t reduced_n, std::string_view fault = {}) {
    require(checkpoint < ep.checkpoints.size());
    const auto start = std::chrono::steady_clock::now();
    History h;
    std::vector<MessageView> input;
    std::vector<SlotDeclaration> declarations;
    // Append the immutable teacher-forced transcript in checkpoint increments.
    for (std::size_t k=0;k<=checkpoint;++k) {
        const auto end = ep.checkpoints[k].end;
        require(end > input.size() && end <= ep.lines.size() && ep.lines[end-1].role == U);
        const auto begin = input.size();
        for (auto i=begin;i<end;++i) input.push_back({static_cast<std::uint64_t>(i+1),ep.lines[i].role,ep.lines[i].text,MessageKind::plain_text});
        require(h.append(std::span<const MessageView>(input).subspan(begin)).ok());
        std::vector<SemanticRecord> records;
        for (const auto & f : ep.facts) if (f.source > begin && f.source <= end) {
            const auto & m = input[static_cast<std::size_t>(f.source-1)];
            require(m.role == U);
            records.push_back({f.source,f.source,0,m.text.size(),f.kind});
            declarations.push_back({f.source,{f.scope,f.slot},f.replaces ? UpdateKind::replacement : UpdateKind::assertion,f.replaces});
        }
        require(h.annotate(records).ok());
    }
    const auto & cp = ep.checkpoints[checkpoint];
    auto pins = cp.pins;
    auto dependencies = cp.dependencies;
    auto revision = h.revision();
    if (fault == "pin") pins.push_back(2);
    if (fault == "dependency") dependencies.push_back({static_cast<std::uint64_t>(cp.end),2});
    if (fault == "stale") --revision;
    const CompileRequest request{revision,declarations,cp.grants,dependencies,pins};
    auto candidate = compile_context(h,request);
    if (!fault.empty() && fault != "tamper") {
        require(!candidate.ok() && candidate.messages.empty() && candidate.omissions.empty());
        return;
    }
    require(candidate.ok() && candidate.omissions.size() == cp.grants.size());
    // Independent partition against the authored grants, exact bytes and IDs.
    std::size_t j=0;
    for (const auto & m : h.messages()) {
        bool omit=false;
        for (const auto & g : cp.grants) if (g.omit_record == m.source_id) omit=true;
        if (!omit) { require(j < candidate.messages.size() && candidate.messages[j] == m); ++j; }
    }
    require(j == candidate.messages.size());
    for (std::size_t i=0;i<cp.grants.size();++i) {
        const auto & e = candidate.omissions[i];
        require(e.grant == cp.grants[i] && e.omitted_source == e.grant.omit_record && e.retained_source == e.grant.witness_record);
    }
    if (fault == "tamper") candidate.messages.front().text = "changed";
    if (assess || !fault.empty()) {
        // Lab O arm only: caller asserts literal rendering and actual counts,
        // and requests no cache reuse; the driver validates observed counters.
        CandidateAssessment a{true,true,true,full_n,reduced_n};
        const auto g = verify_candidate(h,input,request,candidate,{},[](std::span<const Message>,std::span<const Message>,void * p){return *static_cast<CandidateAssessment *>(p);},&a,true);
        const bool approved = g.decision == ForwardDecision::use_candidate;
        if (fault == "tamper") { require(!approved && g.messages.empty()); return; }
        require(approved == (!cp.grants.empty() && reduced_n > 0 && reduced_n < full_n));
        if (approved) require(g.messages == candidate.messages && g.omissions == candidate.omissions);
        std::cout << "{\"approved\":" << (approved?"true":"false") << ",\"messages\":";
        messages(approved ? std::span<const Message>(g.messages) : h.messages());
        std::cout << "}\n";
        return;
    }
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
    std::cout << "{\"episode\":"; write_string(ep.name); std::cout << ",\"checkpoint\":" << checkpoint << ",\"expected\":"; write_string(cp.answer);
    std::cout << ",\"revision\":" << h.revision() << ",\"compile_us\":" << us << ",\"original\":"; messages(h.messages());
    std::cout << ",\"candidate\":"; messages(candidate.messages);
    std::cout << ",\"records\":"; array(h.records(),[](const SemanticRecord & r){std::cout << '[' << r.record_id << ',' << r.source_id << ',' << r.begin << ',' << r.end << ',' << static_cast<unsigned>(r.kind) << ']';});
    std::cout << ",\"declarations\":"; array(std::span<const SlotDeclaration>(declarations),[](const SlotDeclaration & d){std::cout << '[' << d.record_id << ',' << d.slot.scope_id << ',' << d.slot.key_id << ',' << static_cast<unsigned>(d.update) << ',' << d.replaces << ']';});
    std::cout << ",\"grants\":"; grants(cp.grants);
    std::cout << ",\"dependencies\":"; array(std::span<const SourceDependency>(dependencies),[](const SourceDependency & d){std::cout << '[' << d.dependent_source << ',' << d.required_source << ']';});
    std::cout << ",\"pins\":"; array(std::span<const std::uint64_t>(pins),[](std::uint64_t n){std::cout << n;});
    std::cout << "}\n";
}
}
int main(int argc,char **argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "list") {
            std::cout << "{\"episodes\":"; array(std::span<const Episode>(episodes()),[](const Episode & e){std::cout << "{\"name\":"; write_string(e.name); std::cout << ",\"checkpoints\":" << e.checkpoints.size() << '}';}); std::cout << "}\n";
        } else if (argc == 4 && std::string_view(argv[1]) == "emit") run(lookup(argv[2]),number(argv[3]),false,0,0);
        else if (argc == 6 && std::string_view(argv[1]) == "assess") run(lookup(argv[2]),number(argv[3]),true,number(argv[4]),number(argv[5]));
        else if (argc == 3 && std::string_view(argv[1]) == "selftest") {
            const std::string_view fault = argv[2];
            if (fault == "unsupported") {
                for (const MessageView m : {MessageView{1,Role::tool,"tool result",MessageKind::plain_text},MessageView{1,U,"structured",MessageKind::structured}}) {
                    History h; const auto r = h.append(std::span<const MessageView>(&m,1)); require(!r.ok() && h.messages().empty() && h.revision()==0);
                }
            } else { require(fault == "pin" || fault == "dependency" || fault == "stale" || fault == "tamper"); run(lookup("repeat"),2,false,100,50,fault); }
        } else return 2;
        return std::cout ? 0 : 1;
    } catch (const std::exception & e) {std::cerr << e.what() << '\n'; return 1;}
}
