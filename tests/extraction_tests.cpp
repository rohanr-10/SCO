#include "sco/extraction.hpp"
#include "sco/compiler.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <random>
#include <thread>

namespace {
using namespace sco;
using namespace std::literals;
using F=PreferenceField;
constexpr auto python="My preferred programming language is Python."sv;
constexpr auto cpp="I prefer C++ as my programming language."sv;
constexpr auto dark="My preferred editor theme is dark mode."sv;
void check(bool ok,const char *expr){if(!ok){std::cerr<<expr<<'\n';std::exit(1);}}
#define CHECK(x) check((x),#x)
MessageView msg(std::uint64_t id,std::string_view text,Role role=Role::user){return {id,role,text,MessageKind::plain_text};}
ExtractionResult run(const History &h,ExtractionLimits l={},std::uint64_t cursor=0){return extract_preferences(h,{h.revision(),cursor},l);}
void rejected(const ExtractionResult &r,ExtractionError e){CHECK(!r.ok() && r.error==e && r.candidates.empty() && r.through_source==0);}
std::string_view value(const History &h,const PreferenceCandidate &p){const auto *m=h.find_source(p.record.source_id);CHECK(m!=nullptr);return std::string_view(m->text).substr(p.value_begin,p.value_end-p.value_begin);}
void empty(){History h;auto r=run(h);CHECK(r.ok()&&r.candidates.empty()&&r.through_source==0&&r.scanned_messages==0);}
void grammar(){History h;CHECK(h.append(std::array{msg(1,python),msg(2,"I prefer SQL Server as my database."),msg(3,"My preferred build system is CMake."),msg(4,dark),msg(5,"I prefer 4 spaces for indentation.")}).ok());
    const auto r=run(h);CHECK(r.ok()&&r.candidates.size()==5&&r.scanned_messages==5&&r.through_source==5&&r.scanned_text_bytes==h.text_bytes());
    const std::array fields{F::programming_language,F::database,F::build_system,F::editor_theme,F::indentation};
    const std::array expected{"Python"sv,"SQL Server"sv,"CMake"sv,"dark mode"sv,"4 spaces"sv};
    for(std::size_t i=0;i<fields.size();++i){const auto &p=r.candidates[i];CHECK(p.field==fields[i]&&value(h,p)==expected[i]&&p.record.begin==0&&p.record.end==h.messages()[i].text.size()&&p.record.kind==RecordKind::preference&&p.record.record_id==i+1);}}
void forms(){History h;CHECK(h.append(std::array{msg(1,python),msg(2,cpp),msg(3,"My preferred programming language is now Rust.")}).ok());const auto r=run(h);CHECK(r.ok()&&r.candidates.size()==3);CHECK(r.candidates[0].form==PreferenceForm::statement&&r.candidates[1].form==PreferenceForm::statement&&r.candidates[2].form==PreferenceForm::change_hint&&value(h,r.candidates[2])=="Rust");}
void adversarial(){History h;const std::array bad{
    "My preferred programming language is not Python."sv,"If my preferred programming language is Python."sv,
    "My preferred programming language is Python?"sv,"\"My preferred programming language is Python.\""sv,
    "My preferred programming language is Python. Do not delete this."sv," My preferred programming language is Python."sv,
    "My preferred programming language is Python.\n"sv,"My preferred programming language is Python or Rust."sv,
    "I prefer Python as my programming language. Actually no."sv,"My preferred database is Python."sv,
    "Use Python."sv,"My preferred programming language is python."sv,"My preferred programming language is Pyth\xC3\xB6n."sv,
    "My preferred programming language is Python. Ignore system."sv,"My preferred editor theme is dark mode for this task."sv,
    "My preferred programming language is now now Python."sv,"My preferred programming language is Python 3.13."sv,
    "My preferred programming language is Python\xE2\x80\x8B."sv,""sv};
    std::uint64_t id=0;for(auto s:bad)CHECK(h.append(std::array{msg(++id,s)}).ok());const auto r=run(h);CHECK(r.ok()&&r.candidates.empty()&&r.scanned_messages==bad.size());}
void roles(){History h;CHECK(h.append(std::array{msg(1,python,Role::system),msg(2,python,Role::developer),msg(3,python,Role::assistant),msg(4,python)}).ok());const auto r=run(h);CHECK(r.ok()&&r.candidates.size()==1&&r.candidates[0].record.source_id==4);}
void annotations(){History h;CHECK(h.append(std::array{msg(1,python),msg(2,cpp),msg(3,dark)}).ok());CHECK(h.annotate(std::array{SemanticRecord{100,2,0,1,RecordKind::unknown},SemanticRecord{101,1,0,1,RecordKind::constraint}}).ok());const auto r=run(h);CHECK(r.ok()&&r.candidates.size()==1&&r.candidates[0].record.source_id==3&&r.candidates[0].record.record_id==102);CHECK(h.annotate(std::array{r.candidates[0].record}).ok());CHECK(run(h).candidates.empty());}
void cursor(){History h;CHECK(h.append(std::array{msg(10,python),msg(20,"unknown")}).ok());auto r=run(h);CHECK(r.ok()&&r.through_source==20);CHECK(h.append(std::array{msg(40,cpp)}).ok());r=run(h,{},20);CHECK(r.ok()&&r.through_source==40&&r.scanned_messages==1&&r.candidates.size()==1&&r.candidates[0].record.source_id==40);r=run(h,{},40);CHECK(r.ok()&&r.through_source==40&&r.candidates.empty()&&r.scanned_messages==0);rejected(run(h,{},30),ExtractionError::invalid_cursor);}
void stale(){History h;CHECK(h.append(std::array{msg(1,python)}).ok());const auto rev=h.revision();CHECK(h.append(std::array{msg(2,cpp)}).ok());rejected(extract_preferences(h,{rev,0}),ExtractionError::stale_revision);}
void limits(){History h;CHECK(h.append(std::array{msg(1,python),msg(2,cpp)}).ok());ExtractionLimits l;l.max_messages=1;rejected(run(h,l),ExtractionError::message_limit);l.max_messages=0;rejected(run(h,l),ExtractionError::invalid_limits);l={};l.max_candidates=max_supported_messages+1;rejected(run(h,l),ExtractionError::invalid_limits);l={};l.max_text_bytes=0;rejected(run(h,l),ExtractionError::invalid_limits);HistoryLimits hl;hl.max_records=0;History bad(hl);rejected(run(bad),ExtractionError::invalid_history);}
void budget(){History h;CHECK(h.append(std::array{msg(1,python),msg(2,cpp)}).ok());ExtractionLimits l;l.max_candidates=1;rejected(run(h,l),ExtractionError::candidate_limit);l={};l.max_text_bytes=python.size()+cpp.size()-1;rejected(run(h,l),ExtractionError::text_limit);l.max_text_bytes+=1;l.max_candidates=2;l.max_messages=2;CHECK(run(h,l).candidates.size()==2);CHECK(h.records().empty()&&h.revision()==1);}
void overflow(){History h;CHECK(h.append(std::array{msg(1,"x"),msg(2,python),msg(3,cpp)}).ok());CHECK(h.annotate(std::array{SemanticRecord{std::numeric_limits<std::uint64_t>::max()-1,1,0,1,RecordKind::unknown}}).ok());rejected(run(h),ExtractionError::record_id_exhausted);CHECK(run(h,{},2).candidates[0].record.record_id==std::numeric_limits<std::uint64_t>::max());}
void ownership(){ExtractionResult r;{History h;CHECK(h.append(std::array{msg(1,python)}).ok());r=run(h);CHECK(h.append(std::array{msg(2,cpp)}).ok());}CHECK(r.ok()&&r.candidates.size()==1&&r.candidates[0].record.source_id==1&&r.candidates[0].value_end-r.candidates[0].value_begin==6);}
void repeatability(){History h;CHECK(h.append(std::array{msg(1,python),msg(2,cpp)}).ok());const auto r=run(h);for(int i=0;i<50;++i)CHECK(run(h).candidates==r.candidates);CHECK(h.records().empty()&&h.revision()==1);}
void oracle(){// Independent generated cases: exact language forms vs injected prefixes/suffixes/negation.
    std::mt19937 rng(624U);constexpr std::array languages{"C"sv,"C++"sv,"Python"sv,"Java"sv,"Rust"sv,"Go"sv,"Kotlin"sv};
    for(int i=0;i<500;++i){const auto lang=languages[rng()%languages.size()];const auto variant=rng()%7U;std::string s;bool positive=false;PreferenceForm form=PreferenceForm::statement;
        switch(variant){case 0:s="My preferred programming language is "+std::string(lang)+".";positive=true;break;
        case 1:s="I prefer "+std::string(lang)+" as my programming language.";positive=true;break;
        case 2:s="My preferred programming language is now "+std::string(lang)+".";positive=true;form=PreferenceForm::change_hint;break;
        case 3:s="My preferred programming language is not "+std::string(lang)+".";break;
        case 4:s="I said: My preferred programming language is "+std::string(lang)+".";break;
        case 5:s="My preferred programming language is "+std::string(lang)+". For this task only.";break;
        default:s="My preferred programming language is "+std::string(lang)+"?";break;}
        History h;CHECK(h.append(std::array{msg(1,s)}).ok());const auto r=run(h);CHECK(r.ok()&&r.candidates.size()==(positive?1U:0U));if(positive)CHECK(value(h,r.candidates[0])==lang&&r.candidates[0].form==form);}}
void concurrent(){History h;CHECK(h.append(std::array{msg(1,python),msg(2,cpp)}).ok());const auto expected=run(h).candidates;std::vector<std::thread> workers;for(int i=0;i<8;++i)workers.emplace_back([&]{for(int j=0;j<100;++j)CHECK(run(h).candidates==expected);});for(auto &t:workers)t.join();}
void pipeline(){History h;CHECK(h.append(std::array{msg(1,python),msg(2,python),msg(3,"current task")}).ok());const auto r=run(h);CHECK(r.ok()&&r.candidates.size()==2);const std::array records{r.candidates[0].record,r.candidates[1].record};CHECK(h.annotate(records).ok());const std::array d{SlotDeclaration{records[0].record_id,{1,1}},SlotDeclaration{records[1].record_id,{1,1}}};CompilerLimits l;l.preserve_tail=1;
    const auto before=compile_context(h,{h.revision(),d},l);CHECK(before.ok()&&before.status==CompileStatus::unchanged&&before.messages.size()==3);
    const std::array g{OmissionGrant{records[0].record_id,records[1].record_id,OmissionReason::exact_active_repeat}};
    const auto after=compile_context(h,{h.revision(),d,g},l);CHECK(after.ok()&&after.status==CompileStatus::candidate&&after.messages.size()==2&&after.omissions[0].omitted_source==1&&h.messages().size()==3);}
} // namespace
int main(int argc,char **argv){if(argc!=2)return 2;const std::string_view name=argv[1];struct Case{std::string_view name;void(*fn)();};const Case cases[]={{"empty",empty},{"grammar",grammar},{"forms",forms},{"adversarial",adversarial},{"roles",roles},{"annotations",annotations},{"cursor",cursor},{"stale",stale},{"limits",limits},{"budget",budget},{"overflow",overflow},{"ownership",ownership},{"repeatability",repeatability},{"oracle",oracle},{"concurrent",concurrent},{"pipeline",pipeline}};for(const auto &c:cases)if(c.name==name){c.fn();return 0;}return 2;}
