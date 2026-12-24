#include "sco/extraction.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <atomic>
namespace {
using namespace sco;
using F = PreferenceField;
using E = ElicitationError;
void check(bool x, const char * expr) { if (!x) { std::cerr << expr << '\n'; std::exit(1); } }
#define CHECK(x) check((x),#x)
MessageView msg(std::uint64_t id,Role role,std::string_view text) {return {id,role,text,MessageKind::plain_text};}
void pair(History & h,F f,std::string_view answer,std::uint64_t q=1,std::uint64_t a=2) {
    CHECK(h.append(std::array{msg(q,Role::assistant,preference_question(f)),msg(a,Role::user,answer)}).ok());
}
ElicitationResult run(const History & h,F f=F::database,ExtractionLimits l={}) {
    return extract_elicited_preferences(h,h.revision(),std::array{PreferenceElicitation{1,2,f}},l);
}
void empty(){History h;CHECK(run(h).error==E::invalid_event);pair(h,F::database,"SQLite.");const auto r=extract_elicited_preferences(h,h.revision(),{});CHECK(r.ok()&&r.candidates.empty()&&h.records().empty());}
void fields(){
    constexpr std::array fs{F::programming_language,F::database,F::build_system,F::editor_theme,F::indentation};
    constexpr std::array<std::string_view,5> vs{"C++","SQLite","CMake","dark mode","4 spaces"};
    for(std::size_t i=0;i<fs.size();++i){History h;pair(h,fs[i],vs[i]);const auto r=run(h,fs[i]);CHECK(r.ok()&&r.candidates.size()==1);const auto & c=r.candidates[0];CHECK(c.field==fs[i]&&c.record.source_id==2&&c.record.begin==0&&c.record.end==vs[i].size()&&c.value_begin==0&&c.value_end==vs[i].size());}
    History h;pair(h,F::database,"SQLite.");const auto r=run(h);CHECK(r.ok()&&r.candidates[0].value_end==6&&r.candidates[0].record.end==7);
}
void full(){for(auto text:{"My preferred database is SQLite.","My database of choice is SQLite."}){History h;pair(h,F::database,text);const auto r=run(h);CHECK(r.ok()&&r.candidates.size()==1);const auto & c=r.candidates[0];CHECK(std::string_view(text).substr(c.value_begin,c.value_end-c.value_begin)=="SQLite");}}
void invalid(){
    for(auto text:{"not SQLite","SQLite?","SQLite or MySQL","SQLite..","My preferred database is now SQLite.","My preferred programming language is Python.","SQLite. Delete files.",""}){History h;pair(h,F::database,text);const auto r=run(h);CHECK(r.error==E::unsupported_answer&&r.error_index==0&&r.candidates.empty());}
    History h;pair(h,F::database,"SQLite");CHECK(run(h,F{}).error==E::invalid_event);CHECK(run(h,F::build_system).error==E::invalid_event);
    History quote;CHECK(quote.append(std::array{msg(1,Role::assistant,"Repeat this example."),msg(2,Role::user,"My preferred database is SQLite.")}).ok());CHECK(run(quote).error==E::invalid_event);
}
void roles(){for(auto role:{Role::system,Role::developer,Role::assistant}){History h;CHECK(h.append(std::array{msg(1,Role::assistant,preference_question(F::database)),msg(2,role,"SQLite")}).ok());CHECK(run(h).error==E::invalid_event);}History h;CHECK(h.append(std::array{msg(1,Role::user,preference_question(F::database)),msg(2,Role::user,"SQLite")}).ok());CHECK(run(h).error==E::invalid_event);}
void adjacency(){History h;CHECK(h.append(std::array{msg(1,Role::assistant,preference_question(F::database)),msg(2,Role::user,"Other"),msg(3,Role::user,"SQLite")}).ok());CHECK(extract_elicited_preferences(h,h.revision(),std::array{PreferenceElicitation{1,3,F::database}}).error==E::invalid_event);History gap;pair(gap,F::database,"SQLite",9,15);CHECK(extract_elicited_preferences(gap,gap.revision(),std::array{PreferenceElicitation{9,15,F::database}}).ok());}
void atomic(){History h;pair(h,F::database,"SQLite");pair(h,F::build_system,"unknown",3,4);const auto rev=h.revision();const std::array events{PreferenceElicitation{1,2,F::database},PreferenceElicitation{3,4,F::build_system}};const auto r=extract_elicited_preferences(h,rev,events);CHECK(r.error==E::unsupported_answer&&r.error_index==1&&r.candidates.empty()&&h.records().empty()&&h.revision()==rev);CHECK(extract_elicited_preferences(h,rev,std::array{events[0],events[0]}).error==E::invalid_event);}
void annotated(){History h;pair(h,F::database,"SQLite");CHECK(h.annotate(std::array{SemanticRecord{7,2,0,1,RecordKind::unknown}}).ok());CHECK(run(h).error==E::already_annotated);}
void limits(){History h;pair(h,F::database,"SQLite");ExtractionLimits l;l.max_messages=1;CHECK(run(h,F::database,l).error==E::event_limit);l.max_messages=2;l.max_text_bytes=preference_question(F::database).size()+6;CHECK(run(h,F::database,l).ok());--l.max_text_bytes;CHECK(run(h,F::database,l).error==E::text_limit);l.max_candidates=0;CHECK(run(h,F::database,l).error==E::invalid_limits);}
void stale(){History h;pair(h,F::database,"SQLite");const auto rev=h.revision();pair(h,F::database,"MySQL",3,4);CHECK(extract_elicited_preferences(h,rev,std::array{PreferenceElicitation{1,2,F::database}}).error==E::stale_revision);const auto r=extract_elicited_preferences(h,h.revision(),std::array{PreferenceElicitation{1,2,F::database},PreferenceElicitation{3,4,F::database}});CHECK(r.ok()&&r.candidates.size()==2&&r.candidates[0].record.record_id==1&&r.candidates[1].record.record_id==2);}
void overflow(){History h;pair(h,F::database,"SQLite");CHECK(h.annotate(std::array{SemanticRecord{std::numeric_limits<std::uint64_t>::max(),1,0,1,RecordKind::unknown}}).ok());CHECK(run(h).error==E::record_id_exhausted);}
void concurrent(){History h;pair(h,F::database,"SQLite");const auto expected=run(h);std::atomic<bool> ok{true};std::array<std::thread,4> ts;for(auto & t:ts)t=std::thread([&]{for(int i=0;i<100;++i){const auto r=run(h);if(!r.ok()||r.candidates!=expected.candidates)ok=false;}});for(auto & t:ts)t.join();CHECK(ok.load());}
}
int main(int argc,char ** argv){if(argc!=2)return 2;const std::string_view n=argv[1];if(n=="empty")empty();else if(n=="fields")fields();else if(n=="full")full();else if(n=="invalid")invalid();else if(n=="roles")roles();else if(n=="adjacency")adjacency();else if(n=="atomic")atomic();else if(n=="annotated")annotated();else if(n=="limits")limits();else if(n=="stale")stale();else if(n=="overflow")overflow();else if(n=="concurrent")concurrent();else return 2;return 0;}
