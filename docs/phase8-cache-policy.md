# Phase 8.3 — isolated-prefix token-work policy (v0.8.2)

Status: bounded opt-in library primitive, not a deployed adapter or latency model.

## Observations and rationale

The controlled Llama 3.1 8B CPU run on engine revision
`571d0d540df04f25298d0e159e520d9fc62ed121` (operator-reported
RAM cache and chunk reuse disabled) reported 60/60 exact answers,
30 pairs, and no errors. Each measured request reused exactly the lesser
of the immediate prompt common prefix and the new prompt length minus one.
The replacement case reused 30 rather than the 87 reported before isolation.
Two server settings changed, so this is not an isolated causal attribution
of that difference to one particular setting. Raw results remain operator
artifacts, not independent experiments or a checked-in corpus.

| Case | Full tokens | Candidate tokens | Full warm new | Switch new |
|---|---:|---:|---:|---:|
| repeat8 | 171 | 96 | 1 | 22 |
| repeat32 | 531 | 96 | 1 | 22 |
| replacement | 104 | 88 | 1 | 58 |

Current upstream server code also contains chunk reuse logic, which is why a
simple common-prefix assumption must never be applied to arbitrary cache modes:
https://github.com/ggml-org/llama.cpp/blob/master/tools/server/server-context.cpp
This is a moving reference, not a verified copy of the pinned engine.

## Contract

`assess_cache_work` operates on already rendered, exact plain token arrays.
The default is disabled; unknown state denies the candidate. For no-reuse
mode both requests must actually evaluate the full prompt and resident must
be empty. For isolated-prefix mode the host attests the exact valid resident
contiguous prefix at position zero, with no other reuse, eviction, shift,
context rollover, adapter change or concurrent mutation. The host must
establish that the backend uses the following exact accounting rule for
both choices, not simply assume it because the token IDs match:

    reused(P,R) = min(LCP(P,R), |P|-1)
    new(P,R) = |P| - reused(P,R)

For no reuse, reused=0. Both prompts must be nonempty, all token IDs
nonnegative, and each sequence within the configured hard cap of 1,048,576.
Vocabulary membership, token identity across model/configuration changes,
cache eligibility and KV correctness are host responsibilities. A known
empty resident prefix is allowed in isolated mode. The result permits a
candidate only when it strictly reduces total tokens and reduces newly
processed tokens by at least the configured positive margin (default 1).
The margin is in tokens, not time; it is not a calibrated overhead bound.
All pre-validation failures leave counts zero. No allocations or callbacks;
linear bounded scans and constant auxiliary space. Borrowed spans must be
valid and immutable for the call.

## Integration boundary

A positive result may be used as one necessary condition for the existing
trusted `CandidateAssessment.cache_policy_approved` assertion. It cannot
establish task approval, semantic equivalence, template validity or actual
cache safety. It never emits messages or changes the cache, never authorizes
omission, and never replaces `verify_candidate`. On a negative/unknown
result, the adapter should deny the candidate and preserve the original
request. No existing core or benchmark behavior is changed. In particular,
existing benchmark assessors are controlled-fixture callbacks, not production
adapters. No llama.cpp integration or automatic cache state acquisition exists.

## Scope and next gate

New-token count is a proxy only: different prefix lengths change attention
cost, and generation, batch shape, backend, memory, I/O, and optimization
costs may dominate. The conservative rule deliberately rejects equal-work
cases even when memory pressure or future requests might justify compression.
Do not infer guaranteed speedup or memory savings. No production use until
an adapter can bind exact cache state to dispatch (including generation tokens,
slot ownership, model identity, options and revision), and realistic evolving
conversation tests compare end-to-end latency against unchanged caching.
Existing natural-language extraction and task applicability research remains
open. The test suite includes synthetic shapes from the observations, not
actual token arrays, plus exhaustive small-sequence checks against an
independent oracle. Real shadow evaluation and calibration remain future work.
