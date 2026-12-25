#include "sco/projection.hpp"
#include "fault_allocator.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace sco;
void check(bool value,const char * expression) {
    if (!value) { std::cerr << expression << '\n'; std::exit(1); }
}
#define CHECK(x) check((x),#x)
ProjectionFieldView snapshot(std::uint64_t id) {
    return {id,"life",Role::user,ProjectionFieldKind::immutable_snapshot,"payload","data-only",
        {"origin","domain","scope","schema","object","v1"},"contract",true,true};
}
ProjectionFieldView protected_field(std::uint64_t id) {
    return {id,"life",Role::user,ProjectionFieldKind::protected_field,"payload","envelope",{}, {},false,false};
}
void rejected(const ProjectionResult & r,ProjectionError e) {
    CHECK(!r.ok() && r.error==e && r.dispositions.empty() && r.new_omissions==0 && r.comparison_units==0);
}
void defaults() {
    const std::array fields{snapshot(1),snapshot(2)};
    const auto empty=plan_ingestion_projection({"life",{}, {}});
    CHECK(empty.ok() && empty.dispositions.empty());
    const auto r=plan_ingestion_projection({"life",fields,{}});
    CHECK(r.ok() && r.new_omissions==0 && r.dispositions==std::vector<ProjectionDisposition>({{1,0},{2,0}}));
    const auto c=plan_ingestion_projection({"life",fields,{},true});
    CHECK(c.ok() && c.new_omissions==1 && c.dispositions==std::vector<ProjectionDisposition>({{1,0},{2,1}}));
}
void ingestion() {
    std::string long_payload(8192,'x');
    std::array fields{snapshot(1),protected_field(2),snapshot(3),protected_field(4),snapshot(5),protected_field(6)};
    for (const auto i : {0U,2U,4U}) fields[i].payload=long_payload;
    const auto first=plan_ingestion_projection({"life",std::span(fields).first(2),{},true});
    CHECK(first.ok() && first.new_omissions==0);
    const auto second=plan_ingestion_projection({"life",std::span(fields).first(4),first.dispositions,true});
    CHECK(second.ok() && second.new_omissions==1 && second.dispositions[2].witness_source==1);
    const auto third=plan_ingestion_projection({"life",fields,second.dispositions,true});
    CHECK(third.ok() && third.new_omissions==1 && third.dispositions==std::vector<ProjectionDisposition>({{1,0},{2,0},{3,1},{4,0},{5,1},{6,0}}));
    const auto disabled=plan_ingestion_projection({"life",fields,second.dispositions,false});
    CHECK(disabled.ok() && disabled.new_omissions==0 && disabled.dispositions[2].witness_source==1 && disabled.dispositions[4].witness_source==0);
    CHECK(long_payload==std::string(8192,'x') && fields[2].payload==long_payload);
}
void scope() {
    for (std::size_t k=0;k<6;++k) {
        std::array fields{snapshot(1),snapshot(2)};
        auto & id=fields[1].identity;
        const std::array members{&id.origin,&id.domain,&id.scope,&id.schema,&id.object,&id.version};
        *members[k]="different";
        const auto r=plan_ingestion_projection({"life",fields,{},true});
        CHECK(r.ok() && r.new_omissions==0);
    }
    std::array fields{snapshot(1),snapshot(2)};
    fields[1].authorization="new-contract";
    CHECK(plan_ingestion_projection({"life",fields,{},true}).new_omissions==0);
    fields[1].lifetime="foreign";
    rejected(plan_ingestion_projection({"life",fields,{},true}),ProjectionError::invalid_lifetime);
    fields={snapshot(1),snapshot(2)};
    fields[0].identity.origin="ab"; fields[0].identity.domain="c";
    fields[1].identity.origin="a"; fields[1].identity.domain="bc";
    const auto r=plan_ingestion_projection({"life",fields,{},true});
    CHECK(r.ok() && r.new_omissions==0);
}
void conflict() {
    for (unsigned k=0;k<3;++k) {
        std::array fields{snapshot(1),snapshot(2),snapshot(3)};
        if (k==0) fields[2].payload="different";
        if (k==1) fields[2].metadata="different";
        if (k==2) fields[2].role=Role::developer;
        fields[2].repeat_authorized=false;
        rejected(plan_ingestion_projection({"life",fields,{},true}),ProjectionError::identity_conflict);
        rejected(plan_ingestion_projection({"life",fields,{},false}),ProjectionError::identity_conflict);
    }
}
void protected_fields() {
    std::array fields{snapshot(1),protected_field(2),snapshot(3),snapshot(4),snapshot(5)};
    fields[1].role=Role::tool;
    fields[2].repeat_authorized=false;
    fields[3].envelope_omission_safe=false;
    const auto r=plan_ingestion_projection({"life",fields,{},true});
    CHECK(r.ok() && r.dispositions==std::vector<ProjectionDisposition>({{1,0},{2,0},{3,0},{4,0},{5,1}}));
    fields[0].repeat_authorized=false;
    const auto denied=plan_ingestion_projection({"life",fields,{},true});
    CHECK(denied.ok() && denied.new_omissions==0);
}
void visibility() {
    std::array fields{snapshot(1),snapshot(2),snapshot(3),protected_field(4)};
    const std::array prefix{ProjectionDisposition{1,0},ProjectionDisposition{2,1}};
    const auto r=plan_ingestion_projection({"life",fields,prefix,true});
    CHECK(r.ok() && r.dispositions[2].witness_source==1);
    const std::array noncanonical{ProjectionDisposition{1,0},ProjectionDisposition{2,0},ProjectionDisposition{3,2}};
    CHECK(plan_ingestion_projection({"life",fields,noncanonical,true}).ok());
    const std::array chain{ProjectionDisposition{1,0},ProjectionDisposition{2,1},ProjectionDisposition{3,2}};
    rejected(plan_ingestion_projection({"life",fields,chain,true}),ProjectionError::invalid_prefix);
    const std::array absent{ProjectionDisposition{1,0},ProjectionDisposition{2,0},ProjectionDisposition{3,2},ProjectionDisposition{4,1}};
    rejected(plan_ingestion_projection({"life",fields,absent,true}),ProjectionError::invalid_prefix);
    fields[0].repeat_authorized=false;
    rejected(plan_ingestion_projection({"life",fields,prefix,true}),ProjectionError::invalid_prefix);
    rejected(plan_ingestion_projection({"life",fields,prefix,false}),ProjectionError::invalid_prefix);
}
void limits() {
    const std::array fields{snapshot(1),snapshot(2)};
    rejected(plan_ingestion_projection({"life",fields,{},true},{0,100,100}),ProjectionError::invalid_limits);
    rejected(plan_ingestion_projection({"life",fields,{},true},{1,100,100}),ProjectionError::source_limit);
    rejected(plan_ingestion_projection({"life",fields,{},true},{2,1,100}),ProjectionError::source_limit);
    const auto r=plan_ingestion_projection({"life",fields,{},true});
    CHECK(r.ok() && r.comparison_units>1);
    CHECK(plan_ingestion_projection({"life",fields,{},true},{2,max_projection_source_bytes,r.comparison_units}).ok());
    rejected(plan_ingestion_projection({"life",fields,{},true},{2,max_projection_source_bytes,r.comparison_units-1}),ProjectionError::comparison_limit);
    auto field=snapshot(1);
    std::string big(max_projection_field_bytes+1,'x'); field.payload=big;
    rejected(plan_ingestion_projection({"life",std::span(&field,1),{},true}),ProjectionError::invalid_field);
    field=snapshot(1); std::string metadata(max_projection_metadata_bytes,'m'); field.metadata=metadata;
    rejected(plan_ingestion_projection({"life",std::span(&field,1),{},true}),ProjectionError::source_limit);
}
void malformed() {
    std::array fields{snapshot(1),snapshot(2)};
    rejected(plan_ingestion_projection({"",fields,{},true}),ProjectionError::invalid_lifetime);
    fields[1].source_id=1;
    rejected(plan_ingestion_projection({"life",fields,{},true}),ProjectionError::invalid_field);
    fields[1]=snapshot(2); fields[1].role=Role::assistant;
    rejected(plan_ingestion_projection({"life",fields,{},true}),ProjectionError::invalid_field);
    fields[1]=snapshot(2); fields[1].authorization={};
    rejected(plan_ingestion_projection({"life",fields,{},true}),ProjectionError::invalid_field);
    fields[1]=snapshot(2); fields[1].identity.schema={};
    rejected(plan_ingestion_projection({"life",fields,{},true}),ProjectionError::invalid_field);
    fields[1]=snapshot(2); fields[1].kind=static_cast<ProjectionFieldKind>(255);
    rejected(plan_ingestion_projection({"life",fields,{},true}),ProjectionError::invalid_field);
    fields[1]=snapshot(2);
    const std::array wrong{ProjectionDisposition{2,0}};
    rejected(plan_ingestion_projection({"life",fields,wrong,true}),ProjectionError::invalid_prefix);
    const std::array self{ProjectionDisposition{1,1}};
    rejected(plan_ingestion_projection({"life",fields,self,true}),ProjectionError::invalid_prefix);
}
// Independent finite oracle for a restricted alphabet: protected, eligible
// snapshot A/B, unauthorized A, unsafe A. Identity A/B has constant payload.
void oracle() {
    constexpr unsigned alphabet=5, n=5;
    unsigned explored=0;
    for (unsigned code=0;code<3125;++code) {
        unsigned digits=code;
        std::array<unsigned,n> kinds{};
        std::array<ProjectionFieldView,n> fields{};
        for (std::size_t i=0;i<n;++i) {
            const auto kind=digits%alphabet; digits/=alphabet; kinds[i]=kind;
            fields[i]=kind==0 ? protected_field(i+1) : snapshot(i+1);
            if (kind==2) fields[i].identity.object="other";
            if (kind==3) fields[i].repeat_authorized=false;
            if (kind==4) fields[i].envelope_omission_safe=false;
        }
        for (std::size_t cut=0;cut<=n;++cut) {
            // All possible committed retention/omission masks, using the
            // earliest retained matching witness in the finite oracle.
            for (unsigned mask=0;mask<(1U<<cut);++mask) {
                std::vector<ProjectionDisposition> prior,expected;
                std::array<std::uint64_t,3> visible{};
                bool valid=true;
                std::size_t count=0;
                for (std::size_t i=0;i<n;++i) {
                    const auto k=kinds[i];
                    const auto witness=(k==1 || k==2) ? visible[k] : 0;
                    const bool omit=i<cut ? (mask&(1U<<i))!=0 : witness!=0;
                    if (omit && witness==0) { valid=false; break; }
                    const ProjectionDisposition d{i+1,omit?witness:0};
                    if (!omit && (k==1 || k==2) && visible[k]==0) visible[k]=i+1;
                    if (i<cut) prior.push_back(d); else if (omit) ++count;
                    expected.push_back(d);
                }
                if (!valid) continue;
                const auto r=plan_ingestion_projection({"life",fields,prior,true});
                CHECK(r.ok() && r.dispositions==expected && r.new_omissions==count);
                ++explored;
            }
        }
    }
    std::cout << "finite valid prefix comparisons=" << explored << '\n';
    CHECK(explored>18000);
}
void allocation() {
    const std::array fields{snapshot(1),snapshot(2)};
    fault::arm(0);
    const auto failure=plan_ingestion_projection({"life",fields,{},true});
    fault::disarm();
    rejected(failure,ProjectionError::allocation_failure);
    fault::arm(1);
    const auto success=plan_ingestion_projection({"life",fields,{},true});
    fault::disarm();
    CHECK(success.ok() && success.new_omissions==1);
}
}
int main(int argc,char ** argv) {
    if (argc!=2) return 2;
    const std::string_view c=argv[1];
    if(c=="defaults") defaults(); else if(c=="ingestion") ingestion(); else if(c=="scope") scope();
    else if(c=="conflict") conflict(); else if(c=="protected") protected_fields(); else if(c=="visibility") visibility();
    else if(c=="limits") limits(); else if(c=="malformed") malformed(); else if(c=="oracle") oracle();
    else if(c=="allocation") allocation(); else return 2;
    return 0;
}
