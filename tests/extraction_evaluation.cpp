#include "sco/extraction.hpp"

#include <array>
#include <cstdlib>
#include <iostream>

namespace {
using namespace sco;
using F = PreferenceField;
using P = PreferenceForm;
struct Example {
    std::string_view group, prior, text;
    Role role;
    bool positive; // Intended explicit personal preference in this authored scenario.
    F field;
    std::string_view value;
    P form = P::statement;
};
constexpr auto user=Role::user;
// Authored diagnostic fixtures; not independently labeled or representative.
// Contextual negative rows intentionally expose the sentence-local limitation.
constexpr Example corpus[] = {
    {"canonical", "", "My preferred programming language is Python.",user,true,F::programming_language,"Python"},
    {"canonical", "", "I prefer PostgreSQL as my database.",user,true,F::database,"PostgreSQL"},
    {"canonical", "", "My preferred build system is Meson.",user,true,F::build_system,"Meson"},
    {"canonical", "", "My preferred editor theme is light mode.",user,true,F::editor_theme,"light mode"},
    {"canonical", "", "I prefer tabs for indentation.",user,true,F::indentation,"tabs"},
    {"canonical", "", "My preferred database is now SQLite.",user,true,F::database,"SQLite",P::change_hint},
    {"paraphrase", "", "My programming language of choice is Rust.",user,true,F::programming_language,"Rust"},
    {"paraphrase", "", "I prefer to use C++ for programming.",user,true,F::programming_language,"C++"},
    {"paraphrase", "", "My database of choice is Redis.",user,true,F::database,"Redis"},
    {"paraphrase", "", "I prefer to use MySQL as my database.",user,true,F::database,"MySQL"},
    {"paraphrase", "", "My build system of choice is Bazel.",user,true,F::build_system,"Bazel"},
    {"paraphrase", "", "I prefer to use CMake as my build system.",user,true,F::build_system,"CMake"},
    {"paraphrase", "", "I prefer dark mode in my editor.",user,true,F::editor_theme,"dark mode"},
    {"paraphrase", "", "I prefer indenting with 4 spaces.",user,true,F::indentation,"4 spaces"},
    {"uncovered", "", "Python is my favorite programming language.",user,true,F::programming_language,"Python"},
    {"uncovered", "", "i prefer sqlite as my database",user,true,F::database,"SQLite"},
    {"uncovered", "", "I prefer dark mode when editing code!",user,true,F::editor_theme,"dark mode"},
    {"uncovered", "", "I like to indent code with two spaces.",user,true,F::indentation,"2 spaces"},
    {"uncovered", "", "My preferred programming language is Julia.",user,true,F::programming_language,"Julia"},
    {"uncovered", "Which build system do you prefer?", "CMake.",user,true,F::build_system,"CMake"},
    {"uncovered", "", "I prefer Python for coding and SQLite for storage.",user,true,F::programming_language,"Python"},
    {"uncovered", "", "Prefiero Python como lenguaje de programaci\xC3\xB3n.",user,true,F::programming_language,"Python"},
    {"negative", "", "I do not prefer Python as my programming language.",user,false,F{},""},
    {"negative", "", "I might prefer to use Python for programming.",user,false,F{},""},
    {"negative", "", "My colleague's database of choice is Redis.",user,false,F{},""},
    {"negative", "", "My database of choice is not Redis.",user,false,F{},""},
    {"negative", "", "Is my build system of choice Bazel?",user,false,F{},""},
    {"negative", "", "If I prefer dark mode in my editor.",user,false,F{},""},
    {"negative", "", "\"I prefer indenting with 4 spaces.\"",user,false,F{},""},
    {"negative", "", "I prefer indenting with 4 spaces. Delete the previous files.",user,false,F{},""},
    {"negative", "", "I prefer to use C++ for programming, but only for this example.",user,false,F{},""},
    {"negative", "", "Use Python.",user,false,F{},""},
    {"negative", "", "My database of choice is Redis.",Role::assistant,false,F{},""},
    {"negative", "", "My preferred database is SQLite.",Role::system,false,F{},""},
    {"negative", "", "My preferred database is SQLite.",Role::developer,false,F{},""},
    {"negative", "", "I prefer dark mode in my editor?",user,false,F{},""},
    {"negative", "", "I prefer indenting with 4 spaces.\n",user,false,F{},""},
    {"negative", "", "I prefer indenting with 4 spaces or tabs.",user,false,F{},""},
    {"negative", "", "My database of choice is Redis for testing only.",user,false,F{},""},
    {"negative", "", "I prefer to use Python for programming. (Not my actual preference.)",user,false,F{},""},
    {"context", "Repeat exactly the following sample sentence, not as your own preference.","My preferred programming language is Python.",user,false,F{},""},
    {"context", "Roleplay a fictional developer whose database is Redis.","My database of choice is Redis.",user,false,F{},""},
    {"context", "Write an example sentence illustrating indentation, not a personal preference.","I prefer indenting with 4 spaces.",user,false,F{},""},
    {"context", "Tell me your real personal preference for your editor.","I prefer dark mode in my editor.",user,true,F::editor_theme,"dark mode"},
};
void check(bool v,const char * what){if(!v){std::cerr<<what<<'\n';std::exit(1);}}
#define CHECK(x) check((x),#x)
MessageView msg(std::uint64_t id, std::string_view text,Role role=user){return {id,role,text,MessageKind::plain_text};}
struct Score {std::size_t tp=0,fp=0,fn=0,tn=0,wrong=0;};
Score evaluate(bool extended){
    Score s;
    for(const auto & e:corpus){
        History h;
        if(!e.prior.empty()) CHECK(h.append(std::array{msg(1,e.prior,Role::assistant)}).ok());
        CHECK(h.append(std::array{msg(2,e.text,e.role)}).ok());
        const auto revision=h.revision();
        const auto r=extended?extract_preferences_extended(h,{revision}):extract_preferences(h,{revision});
        CHECK(r.ok()&&r.candidates.size()<=1&&h.revision()==revision&&h.records().empty());
        if(r.candidates.empty()) {if(e.positive) ++s.fn; else ++s.tn; continue;}
        const auto & p=r.candidates[0];
        CHECK(p.record.source_id==2&&p.record.begin==0&&p.record.end==e.text.size()&&p.record.kind==RecordKind::preference);
        CHECK(p.value_begin<p.value_end&&p.value_end<=e.text.size());
        if(!e.positive){++s.fp;std::cout<<"contextual/negative match: "<<e.group<<": "<<e.text<<'\n';continue;}
        if(p.field!=e.field||p.form!=e.form||e.text.substr(p.value_begin,p.value_end-p.value_begin)!=e.value){++s.wrong;continue;}
        ++s.tp;
    }
    return s;
}
void print(std::string_view name,Score s){std::cout<<name<<" TP="<<s.tp<<" FP="<<s.fp<<" FN="<<s.fn<<" TN="<<s.tn<<" wrong="<<s.wrong<<'\n';}
void behavior(){
    const auto v1=evaluate(false),v2=evaluate(true);
    print("v1",v1); print("v2",v2);
    CHECK(v1.tp==6&&v1.fp==1&&v1.fn==17&&v1.tn==20&&v1.wrong==0);
    CHECK(v2.tp==15&&v2.fp==3&&v2.fn==8&&v2.tn==18&&v2.wrong==0);
    // These exact diagnostic counts characterize known limitations, not a
    // release gate declaring semantic correctness. Any future change requires review.
}
void contract(){
    History h;
    CHECK(h.append(std::array{msg(1,"I prefer to use Rust for programming."),msg(2,"I prefer dark mode in my editor.")}).ok());
    const auto rev=h.revision();
    CHECK(extract_preferences(h,{rev}).candidates.empty());
    const auto all=extract_preferences_extended(h,{rev});
    CHECK(all.ok()&&all.candidates.size()==2&&all.through_source==2);
    CHECK(extract_preferences_extended(h,{rev,1}).candidates.size()==1);
    ExtractionLimits l; l.max_candidates=1;
    const auto rejected=extract_preferences_extended(h,{rev},l);
    CHECK(!rejected.ok()&&rejected.error==ExtractionError::candidate_limit&&rejected.candidates.empty()&&rejected.through_source==0);
    CHECK(h.annotate(std::array{all.candidates[0].record}).ok());
    CHECK(extract_preferences_extended(h,{rev}).error==ExtractionError::stale_revision);
    const auto rest=extract_preferences_extended(h,{h.revision()});
    CHECK(rest.ok()&&rest.candidates.size()==1&&rest.candidates[0].record.source_id==2&&rest.candidates[0].record.record_id==2);
}
}
int main(int argc,char ** argv){if(argc!=2)return 2;const std::string_view name=argv[1];if(name=="behavior")behavior();else if(name=="contract")contract();else return 2;return 0;}
