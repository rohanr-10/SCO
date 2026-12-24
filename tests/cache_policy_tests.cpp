#include "sco/cache_policy.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

namespace {
using namespace sco;
using Tokens = std::vector<std::int32_t>;
void check(bool ok, const char * expr) { if (!ok) { std::cerr << expr << '\n'; std::exit(1); } }
#define CHECK(x) check((x), #x)
void denied(const CacheWorkResult & r, CacheWorkReason reason) {
    CHECK(!r.permits_candidate() && r.reason == reason);
}
void zero(const CacheWorkResult & r) {
    CHECK(r.original_reused == 0 && r.candidate_reused == 0 && r.original_new == 0 && r.candidate_new == 0);
}
void defaults() {
    const Tokens a{1,2,3}, b{1,3};
    const auto disabled = assess_cache_work({a,b});
    denied(disabled,CacheWorkReason::disabled); zero(disabled);
    const auto unknown = assess_cache_work({a,b,{},CacheWorkMode::unknown,true});
    denied(unknown,CacheWorkReason::unknown_cache); zero(unknown);
}
void cold() {
    const Tokens a{1,2,3,4}, b{1,4};
    const auto r = assess_cache_work({a,b,{},CacheWorkMode::no_reuse,true});
    CHECK(r.permits_candidate() && r.original_new == 4 && r.candidate_new == 2);
    CHECK(r.original_reused == 0 && r.candidate_reused == 0);
}
void warm() {
    const Tokens a{1,2,3,4}, b{1,4};
    const auto r = assess_cache_work({a,b,a,CacheWorkMode::isolated_prefix,true});
    denied(r,CacheWorkReason::no_work_savings);
    CHECK(r.original_reused == 3 && r.candidate_reused == 1 && r.original_new == 1 && r.candidate_new == 1);
    const Tokens c{1,4,5}, original{1,2,3,4,5};
    const auto switched = assess_cache_work({original,c,original,CacheWorkMode::isolated_prefix,true});
    denied(switched,CacheWorkReason::no_work_savings);
    CHECK(switched.original_new == 1 && switched.candidate_new == 2);
    const auto already_reduced = assess_cache_work({original,c,c,CacheWorkMode::isolated_prefix,true});
    CHECK(already_reduced.permits_candidate() && already_reduced.original_new == 4 && already_reduced.candidate_new == 1);
}
void append() {
    const Tokens resident{1,2}, a{1,2,3,4,5}, b{1,2,5};
    const auto r = assess_cache_work({a,b,resident,CacheWorkMode::isolated_prefix,true});
    CHECK(r.permits_candidate() && r.original_reused == 2 && r.candidate_reused == 2 && r.original_new == 3 && r.candidate_new == 1);
    const Tokens longer{1,2,3,4,5,6};
    const auto r2 = assess_cache_work({a,b,longer,CacheWorkMode::isolated_prefix,true});
    denied(r2,CacheWorkReason::no_work_savings);
    CHECK(r2.original_reused == 4 && r2.candidate_reused == 2);
}
void margin() {
    const Tokens a{1,2,3,4}, b{1,4};
    const CacheWorkRequest req{a,b,{},CacheWorkMode::no_reuse,true};
    CHECK(assess_cache_work(req,{4,2}).permits_candidate());
    denied(assess_cache_work(req,{4,3}),CacheWorkReason::insufficient_savings);
    denied(assess_cache_work({b,a,{},CacheWorkMode::no_reuse,true}),CacheWorkReason::no_token_reduction);
    denied(assess_cache_work({a,a,{},CacheWorkMode::no_reuse,true}),CacheWorkReason::no_token_reduction);
}
void invalid() {
    const Tokens a{1,2,3}, b{1}, negative{-1};
    const CacheWorkRequest req{a,b,{},CacheWorkMode::no_reuse,true};
    for (auto limits : {CacheWorkLimits{0,1},CacheWorkLimits{max_cache_policy_tokens+1,1},CacheWorkLimits{3,0},CacheWorkLimits{3,4}}) {
        const auto r = assess_cache_work(req,limits); denied(r,CacheWorkReason::invalid_limits); zero(r);
    }
    const auto size = assess_cache_work(req,{2,1}); denied(size,CacheWorkReason::invalid_input); zero(size);
    for (const auto & bad : {CacheWorkRequest{{},b,{},CacheWorkMode::no_reuse,true},
        CacheWorkRequest{a,{}, {},CacheWorkMode::no_reuse,true},
        CacheWorkRequest{a,b,b,CacheWorkMode::no_reuse,true},
        CacheWorkRequest{negative,b,{},CacheWorkMode::no_reuse,true},
        CacheWorkRequest{a,negative,{},CacheWorkMode::no_reuse,true},
        CacheWorkRequest{a,b,negative,CacheWorkMode::isolated_prefix,true},
        CacheWorkRequest{a,b,{},static_cast<CacheWorkMode>(255),true}}) {
        const auto r = assess_cache_work(bad); denied(r,CacheWorkReason::invalid_input); zero(r);
    }
    const Tokens big(max_cache_policy_tokens+1,0);
    const auto r = assess_cache_work({a,b,big,CacheWorkMode::isolated_prefix,true});
    denied(r,CacheWorkReason::invalid_input); zero(r);
    const Tokens max(max_cache_policy_tokens,0);
    CHECK(assess_cache_work({max,b,{},CacheWorkMode::no_reuse,true}).permits_candidate());
}
// Independent brute oracle: enumerate every possible prefix length.
std::size_t oracle(std::span<const std::int32_t> p,std::span<const std::int32_t> r) {
    std::size_t best=0;
    for (std::size_t n=0;n<p.size() && n<=r.size();++n) {
        bool same=true;
        for (std::size_t i=0;i<n;++i) if (p[i]!=r[i]) same=false;
        if (same) best=n;
    }
    return best;
}
void exhaustive() {
    std::vector<Tokens> seqs{{}};
    for (std::size_t len=1;len<=4;++len) {
        for (unsigned bits=0;bits<(1U<<len);++bits) {
            Tokens t;
            for (std::size_t i=0;i<len;++i) t.push_back(static_cast<std::int32_t>((bits>>i)&1U));
            seqs.push_back(t);
        }
    }
    std::size_t count=0;
    for (const auto & a:seqs) for (const auto & b:seqs) for (const auto & r:seqs) {
        if (a.empty() || b.empty()) continue;
        const auto x=assess_cache_work({a,b,r,CacheWorkMode::isolated_prefix,true});
        const auto ao=oracle(a,r), bo=oracle(b,r);
        CHECK(x.original_reused==ao && x.candidate_reused==bo);
        CHECK(x.original_new==a.size()-ao && x.candidate_new==b.size()-bo);
        CHECK(x.permits_candidate()==(b.size()<a.size() && b.size()-bo<a.size()-ao));
        ++count;
    }
    CHECK(count==27900); std::cout << count << " oracle comparisons\n";
}
void observed_shapes() {
    // Synthetic token IDs matching observed lengths and common prefixes.
    using Shape = std::array<std::size_t,3>;
    for (const auto & shape : {Shape{171,96,74}, Shape{531,96,74}, Shape{104,88,30}}) {
        const Tokens a(shape[0],1);
        Tokens b(shape[1],2);
        for (std::size_t i=0;i<shape[2];++i) b[i]=1;
        const auto cold_result=assess_cache_work({a,b,{},CacheWorkMode::no_reuse,true});
        CHECK(cold_result.permits_candidate());
        const auto warm_result=assess_cache_work({a,b,a,CacheWorkMode::isolated_prefix,true});
        denied(warm_result,CacheWorkReason::no_work_savings);
        CHECK(warm_result.original_new==1 && warm_result.candidate_new==shape[1]-shape[2]);
    }
}
}
int main(int argc,char ** argv) {
    if (argc!=2) return 2;
    const std::string_view name=argv[1];
    if (name=="defaults") defaults();
    else if (name=="cold") cold();
    else if (name=="warm") warm();
    else if (name=="append") append();
    else if (name=="margin") margin();
    else if (name=="invalid") invalid();
    else if (name=="exhaustive") exhaustive();
    else if (name=="observed_shapes") observed_shapes();
    else return 2;
    return 0;
}
