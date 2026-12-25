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
            {{2,1,1},{3,1,2}}, {{5,"Tuesday",{},{},{2,3}}, {7,"Cedar Hall",{},{},{2,3}}, {9,"unknown",{},{},{2,3}}}},
        {"incident", {{S,instruction},
            {U,"The primary notification channel for the warehouse incident response is email."},
            {A,"The response plan has a single primary notification channel recorded."},
            {U,"The primary notification channel for the warehouse incident response is now SMS."},
            {A,"The updated channel is recorded; the previous statement is still in the transcript."},
            {U,"The overnight handoff starts at midnight. The on-call lead is Mira. The status report is due before the next morning shift."},
            {A,"I have recorded the handoff instructions separately from the notification channel."},
            {U,"What is the current primary notification channel? Reply with its name only."}, {A,"SMS"},
            {U,"What was the notification channel before the change? Reply with its name only."}, {A,"email"},
            {U,"Who is the on-call lead? Reply with the name only."}},
            {{2,1,1},{4,1,1,2}}, {{8,"SMS",{{2,4,replace}},{},{4,6}}, {10,"email",{},{},{2,4,6}}, {12,"Mira",{},{},{2,4,6}}}},
        {"build_report", {{S,instruction},
            {U,"The build configuration for the desktop release uses CMake with the Ninja generator. The release preset enables optimization and disables experimental networking. The configuration is stored in the repository, not in a developer's temporary directory."},
            {A,"I have noted the release build configuration."},
            {U,"The test artifact contains the log, the platform identifier and the source revision. Keep its checksum with the artifact rather than copying it into the release notes. The packaging step is separate from the test step."},
            {A,"The test artifact and packaging step are distinct in this workflow."},
            {U,"The build configuration for the desktop release uses CMake with the Ninja generator. The release preset enables optimization and disables experimental networking. The configuration is stored in the repository, not in a developer's temporary directory."},
            {A,"I have the same build configuration recorded again."},
            {U,"The release reviewer needs the test result before the package is signed. A failed test is not grounds to silently change the configuration."},
            {A,"I will keep the review and build details separate."},
            {U,"Which generator does the desktop release use? Reply with the generator name only."}, {A,"Ninja"},
            {U,"What build system does the release use? Reply with its name only."}, {A,"CMake"},
            {U,"Which networking feature is disabled in the release preset? Reply experimental or standard."}, {A,"experimental"},
            {U,"Was the build configuration stated twice in user messages? Reply yes or no."}},
            {{2,1,1},{6,1,1}}, {{10,"Ninja",{{2,6,repeat}},{},{4,6,8}}, {12,"CMake",{{2,6,repeat}},{},{4,6,8}}, {14,"experimental",{{2,6,repeat}},{},{4,6,8}}, {16,"yes",{},{},{2,4,6,8}}}},
        {"event_plan", {{S,instruction},
            {U,"The accessibility desk for the conference is located beside the north entrance. Guests can request assistance there before the opening session."},
            {A,"The accessibility desk location is recorded."},
            {U,"The volunteer briefing takes place in Willow Room before the public doors open. The briefing location is separate from the main auditorium."},
            {A,"The briefing location is recorded independently."},
            {U,"The accessibility desk for the conference is located beside the north entrance. Guests can request assistance there before the opening session."},
            {A,"The desk location has been stated again."},
            {U,"The volunteer briefing takes place in Willow Room before the public doors open. The briefing location is separate from the main auditorium."},
            {A,"The briefing location has also been stated again."},
            {U,"Which entrance is beside the accessibility desk? Reply north or south."}, {A,"north"},
            {U,"Where is the volunteer briefing? Reply with the room name only."}, {A,"Willow Room"},
            {U,"How many separate user messages stated the accessibility desk location? Reply with the number only."}},
            {{2,1,1},{4,1,2},{6,1,1},{8,1,2}}, {{10,"north",{{2,6,repeat},{4,8,repeat}},{},{6,8}}, {12,"Willow Room",{{2,6,repeat},{4,8,repeat}},{},{6,8}}, {14,"2",{},{},{2,4,6,8}}}},
        {"release_constraint", {{S,instruction},
            {U,"Do not publish an unsigned package."}, {A,"The publication constraint is recorded."},
            {U,"The package identifier is Indigo. The release notes describe only changes that have been reviewed. A test build is available for internal evaluation, but the distribution decision is separate."},
            {A,"The identifier and review details are recorded."},
            {U,"Do not publish an unsigned package."},
            {A,"The repeated publication constraint is still in effect."},
            {U,"The draft checklist refers to my first publication instruction. Keep the original wording available so the checklist can cite it."},
            {A,"The first instruction remains available for citation."},
            {U,"May an unsigned package be published? Reply yes or no."}, {A,"no"},
            {U,"What is the package identifier? Reply with the identifier only."}, {A,"Indigo"},
            {U,"What exact words did I use in the first publication instruction? Copy the sentence including its period."}},
            {{2,1,1,0,RecordKind::constraint},{6,1,1,0,RecordKind::constraint}}, {{10,"no",{},{{8,2}},{2,4,6}}, {12,"Indigo",{},{{8,2}},{2,4,6}}, {14,"Do not publish an unsigned package.",{},{{8,2},{14,2}},{2,4,6}}}},
        {"shipping_chain", {{S,instruction},
            {U,"The preferred carrier for the sample shipment is Falcon."},
            {A,"I have recorded the initial carrier."},
            {U,"The preferred carrier for the sample shipment is now Heron."},
            {A,"The first carrier change is recorded."},
            {U,"The preferred carrier for the sample shipment is now Kestrel."},
            {A,"The second carrier change is recorded."},
            {U,"The sample needs protective packaging and a tracking reference. The delivery address is not supplied in this conversation, and no package has been dispatched."},
            {A,"I have noted the packaging requirement and missing address."},
            {U,"Which carrier is currently preferred? Reply with the name only."}, {A,"Kestrel"},
            {U,"Which carrier was preferred immediately before the current one? Reply with the name only."}, {A,"Heron"},
            {U,"Which carrier was originally preferred? Reply with the name only."}},
            {{2,1,1,0,RecordKind::preference},{4,1,1,2,RecordKind::preference},{6,1,1,4,RecordKind::preference}}, {{10,"Kestrel",{{4,6,replace}},{},{2,6,8}}, {12,"Heron",{},{},{2,4,6,8}}, {14,"Falcon",{},{},{2,4,6,8}}}},
        {"conflicting_reports", {{S,instruction},
            {U,"The afternoon room temperature reported by Sensor A was 21 degrees Celsius."},
            {A,"The first sensor report is recorded."},
            {U,"The afternoon room temperature reported by Sensor B was 24 degrees Celsius."},
            {A,"The second report gives a different temperature."},
            {U,"The sensor log is for the same room and the same observation period. Neither report has been independently validated, and neither sensor has been designated authoritative. Keep the measurements separate."},
            {A,"There is no confirmed replacement of either reported measurement."},
            {U,"The maintenance team has not yet supplied a calibrated reference measurement. The issue will be investigated before an official room reading is published."},
            {A,"No confirmed room reading has been supplied."},
            {U,"Do the sensor reports agree? Reply yes or no."}, {A,"no"},
            {U,"What temperature did Sensor B report? Reply with the number only."}, {A,"24"},
            {U,"What is the independently calibrated reference reading? Reply with the number or unknown."}},
            {{2,1,1},{4,1,1}}, {{10,"no",{},{},{2,4,6,8}}, {12,"24",{},{},{2,4,6,8}}, {14,"unknown",{},{},{2,4,6,8}}}}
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
void run(const Episode & ep, std::size_t checkpoint, bool assess, std::size_t full_n, std::size_t reduced_n, std::string_view fault = {}, std::size_t mask = 0) {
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
    // Nonzero mask selects a subset of the registered grants, never a new grant.
    // The ordinary emit/assess and fault-test protocol stays byte-compatible.
    auto selected = cp.grants;
    if (mask != 0) {
        require(cp.grants.size() <= 4 && mask < (std::size_t{1} << cp.grants.size()));
        selected.clear();
        for (std::size_t i=0;i<cp.grants.size();++i)
            if ((mask & (std::size_t{1} << i)) != 0) selected.push_back(cp.grants[i]);
    }
    const CompileRequest request{revision,declarations,selected,dependencies,pins};
    auto candidate = compile_context(h,request);
    if (!fault.empty() && fault != "tamper") {
        require(!candidate.ok() && candidate.messages.empty() && candidate.omissions.empty());
        return;
    }
    require(candidate.ok() && candidate.omissions.size() == selected.size());
    // Independent partition against the authored grants, exact bytes and IDs.
    std::size_t j=0;
    for (const auto & m : h.messages()) {
        bool omit=false;
        for (const auto & g : selected) if (g.omit_record == m.source_id) omit=true;
        if (!omit) { require(j < candidate.messages.size() && candidate.messages[j] == m); ++j; }
    }
    require(j == candidate.messages.size());
    for (std::size_t i=0;i<selected.size();++i) {
        const auto & e = candidate.omissions[i];
        require(e.grant == selected[i] && e.omitted_source == e.grant.omit_record && e.retained_source == e.grant.witness_record);
    }
    if (fault == "tamper") candidate.messages.front().text = "changed";
    if (assess || !fault.empty()) {
        // Lab O arm only: caller asserts literal rendering and actual counts,
        // and requests no cache reuse; the driver validates observed counters.
        CandidateAssessment a{true,true,true,full_n,reduced_n};
        const auto g = verify_candidate(h,input,request,candidate,{},[](std::span<const Message>,std::span<const Message>,void * p){return *static_cast<CandidateAssessment *>(p);},&a,true);
        const bool approved = g.decision == ForwardDecision::use_candidate;
        if (fault == "tamper") { require(!approved && g.messages.empty()); return; }
        require(approved == (!selected.empty() && reduced_n > 0 && reduced_n < full_n));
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
    std::cout << ",\"grants\":"; grants(selected);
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
        else if (argc == 5 && std::string_view(argv[1]) == "emit_subset") {
            const auto mask = number(argv[4]); require(mask != 0);
            run(lookup(argv[2]),number(argv[3]),false,0,0,{},mask);
        } else if (argc == 7 && std::string_view(argv[1]) == "assess_subset") {
            const auto mask = number(argv[4]); require(mask != 0);
            run(lookup(argv[2]),number(argv[3]),true,number(argv[5]),number(argv[6]),{},mask);
        } else if (argc == 3 && std::string_view(argv[1]) == "selftest") {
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
