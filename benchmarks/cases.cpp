// Controlled benchmark scenarios. No arbitrary caller input or inferred grants.
#include <sco/verification.hpp>
#include <charconv>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace sco;
using Clock = std::chrono::steady_clock;
void require(bool ok) { if (!ok) throw std::runtime_error("benchmark contract failed"); }
std::size_t number(std::string_view s) {
    std::size_t n = 0;
    const auto r = std::from_chars(s.data(), s.data()+s.size(), n);
    require(r.ec == std::errc{} && r.ptr == s.data()+s.size() && n <= 1'048'576);
    return n;
}
void write_json_string(std::string_view s) {
    std::cout << '"';
    for (char ch : s) {
        if (ch == '"' || ch == '\\') std::cout << '\\' << ch;
        else if (ch == '\n') std::cout << "\\n";
        else if (static_cast<unsigned char>(ch) < 32U) throw std::runtime_error("unsupported fixture byte");
        else std::cout << ch;
    }
    std::cout << '"';
}
void messages(std::span<const Message> ms) {
    std::cout << '[';
    bool first = true;
    for (const auto & m : ms) {
        if (!first) std::cout << ',';
        first = false;
        require(m.role == Role::user);
        std::cout << "{\"role\":\"user\",\"content\":"; write_json_string(m.text); std::cout << '}';
    }
    std::cout << ']';
}
void run(std::string_view name, bool assess, std::size_t original_n, std::size_t candidate_n) {
    const bool historical = name == "historical";
    const bool replacement = name == "replacement";
    require(historical || replacement || name == "repeat8" || name == "repeat32");
    const std::size_t count = replacement ? 2 : name == "repeat32" ? 32 : 8;
    const std::string_view fact = "The database selected for the Atlas project is SQLite.";
    const std::string_view old = "The previous database selected for the Atlas project was PostgreSQL.";
    const std::string_view task = historical ?
        "How many times did I state the Atlas database selection in this conversation? Reply with the number only." :
        "Which database is currently selected for the Atlas project? Reply with the database name only.";
    const std::string_view answer = historical ? "8" : "SQLite";
    std::vector<MessageView> input;
    std::vector<SemanticRecord> records;
    std::vector<SlotDeclaration> declarations;
    std::vector<OmissionGrant> grants;
    const auto started = Clock::now();
    for (std::size_t i=0; i<count; ++i) {
        const auto id = static_cast<std::uint64_t>(i+1);
        const auto text = replacement && i == 0 ? old : fact;
        input.push_back({id,Role::user,text,MessageKind::plain_text});
        records.push_back({id,id,0,text.size(),RecordKind::fact});
        declarations.push_back({id,{1,1},replacement && i == 1 ? UpdateKind::replacement : UpdateKind::assertion,
                                replacement && i == 1 ? 1U : 0U});
    }
    if (replacement) {
        input.push_back({3,Role::user,"Use the current project selection.",MessageKind::plain_text});
        input.push_back({4,Role::user,"Do not include an explanation.",MessageKind::plain_text});
        grants.push_back({1,2,OmissionReason::explicit_replacement});
    } else if (!historical) {
        // Default four-message tail: keep final three facts and the task.
        for (std::size_t i=1; i<=count-3; ++i) {
            grants.push_back({static_cast<std::uint64_t>(i),static_cast<std::uint64_t>(count),OmissionReason::exact_active_repeat});
        }
    }
    input.push_back({static_cast<std::uint64_t>(input.size()+1),Role::user,task,MessageKind::plain_text});
    History history;
    require(history.append(input).ok() && history.annotate(records).ok());
    const CompileRequest request{history.revision(),declarations,grants};
    const auto candidate = compile_context(history,request);
    require(candidate.ok() && candidate.omissions.size() == grants.size());
    const auto compile_us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-started).count();
    if (!assess) {
        std::cout << "{\"case\":"; write_json_string(name);
        std::cout << ",\"expected\":"; write_json_string(answer);
        std::cout << ",\"original\":"; messages(history.messages());
        std::cout << ",\"candidate\":"; messages(candidate.messages);
        std::cout << ",\"omissions\":" << candidate.omissions.size() << ",\"build_compile_us\":" << compile_us << "}\n";
        return;
    }
    // Only the dedicated benchmark driver calls this mode, after checking
    // rendered prompt text and measuring tokens on the selected model.
    CandidateAssessment assessment{!historical,true,true,original_n,candidate_n};
    const auto verify_started = Clock::now();
    const auto gate = verify_candidate(history,input,request,candidate,{},
        [](std::span<const Message>,std::span<const Message>,void * p) {
            return *static_cast<CandidateAssessment *>(p);
        },&assessment,true);
    const auto verify_us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-verify_started).count();
    const bool approved = gate.decision == ForwardDecision::use_candidate;
    require(approved == (!historical && candidate_n > 0 && candidate_n < original_n));
    std::cout << "{\"approved\":" << (approved ? "true" : "false") << ",\"verify_us\":" << verify_us << ",\"messages\":";
    messages(approved ? std::span<const Message>(gate.messages) : history.messages());
    std::cout << "}\n";
}
}
int main(int argc, char ** argv) {
    try {
        if (argc == 3 && std::string_view(argv[1]) == "emit") run(argv[2],false,0,0);
        else if (argc == 5 && std::string_view(argv[1]) == "assess") run(argv[2],true,number(argv[3]),number(argv[4]));
        else return 2;
        return std::cout ? 0 : 1;
    } catch (const std::exception & e) { std::cerr << e.what() << '\n'; return 1; }
}
