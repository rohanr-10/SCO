# Phase 8.4.4a — sequential warm-cache development diagnostic (v0.8.6)

## Decision and scope

The v0.8.5 balanced cold comparison completed 592/592 requests (37 checkpoints,
12 episodes, four arms and four repetitions). SCO saved 4.4823% of prompt tokens,
introduced no new strict or format-diagnostic errors, and lost no declared source
obligations; aggregate latency improved 2.4329%, while median paired trajectory
latency was essentially unchanged. The strict gate failed in both F and O. The
previous development experiment isolated a terminal-period mismatch; the
balanced summary reproduces those counts but does not identify individual rows.
Neither performance targets nor independent semantic qualification are met.

This increment does not change the production library algorithms, the old
benchmark runners, or the registered corpus. It adds a bounded executable for
calling the actual existing `assess_cache_work` policy with hypothetical token
sequences, and a sequential F/O diagnostic. It does **not** implement or qualify
a production live cache-aware C arm. There is no authority to dispatch based on
an estimated resident prefix. The original verifier's cold diagnostic assessor
is reused only for the deliberately cache-unaware experimental O arm; it is not
a live cache authorization mechanism.

## Pinned server and cache contract

Engine revision: `571d0d540df04f25298d0e159e520d9fc62ed121`.
The pinned [server README](https://github.com/ggml-org/llama.cpp/blob/571d0d540df04f25298d0e159e520d9fc62ed121/tools/server/README.md)
documents `/completion`, `cache_prompt`, `id_slot`, timing counters, stop types,
raw generated tokens, and `/props`. The pinned
[server context source](https://github.com/ggml-org/llama.cpp/blob/571d0d540df04f25298d0e159e520d9fc62ed121/tools/server/server-context.cpp)
shows sampled tokens being appended to the slot prompt during decoding. The
prior submitted prompt alone is not an exact cache-state snapshot. Returned
text, re-tokenized text, and output-token IDs cannot establish actual KV state,
positions, or eviction status. The API timing counters are observations after
dispatch, not a reservation or attestation before dispatch.

Run on a dedicated loopback server with one slot, context 8192, no speculation,
no other clients, CPU threads=6, same GGUF and engine as the cold benchmark,
`--reasoning off --cache-ram 0 --cache-reuse 0`. Operator records startup options;
`/props` must report one slot, context 8192, no speculation and the expected
model path. These checks do not attest all startup settings or exclusive access.
Do not change the engine source or enable additional caching mechanisms during
this experiment. Each trajectory starts with `cache_prompt=false` and later
requests use `true`, all with slot 0. The first request must report zero reused
tokens. This establishes observed no reuse, not a physically empty machine.

## Conditional shadow and observations

For submitted prompt P, prior submitted prompt R, and prior generated-token
count g, assume the entire R is retained as a valid contiguous prefix and the
resident sequence is R followed by at most g unknown tokens. This is a
hypothesis, not a fact established from the HTTP API. Assume the isolated-prefix
cache policy, no shifting, no eviction, no alternate reuse and at least one
new prompt token. The lower reuse bound is min(LCP(P,R), |P|-1). The upper bound
is identical unless the whole R matches, in which case it is bounded by
min(|P|-1, |R|+g). For a cold request both bounds are zero. New-work bounds
are the complement of reuse bounds in the prompt length. These intervals can
be conservative because the possible suffix is shared by both choices.

For each approved O proposal, the runner invokes the native policy with R alone
(or no_reuse for the first request), and independently checks its returned
counts. The reported conditional verdict compares the two new-work intervals:
only if the candidate upper bound is below the original lower bound is there a
guaranteed candidate work advantage under the stated assumptions. Ties favor
full context; overlapping intervals are inconclusive unless the original's
upper bound is no larger than the candidate's lower bound. No shadow verdict
changes forwarding. Report `actual_cache_authority=false` for all shadows and
`live_cache_aware_qualified=false` for the entire campaign.

Each observed reused count is checked against the conditional interval. A
mismatch is recorded, not discarded. Invalid accounting, prompt truncation,
model mismatch, missing termination evidence, or generation reaching the limit
stops the campaign with a partial failure record. Valid but inconsistent cache
observations fail the separate cache-observation gate. Positive warm reuse in
each arm is also required. Even all observations inside their intervals cannot
prove exact resident state or general validity of the assumptions.

## Registration and measurement

Same 37 immutable checkpoints (digest
`2779641aef2ac163dde1be8dfd0dd4784e4f95cec3d1a1ba8e656f455b803e9b`), F and O
only. The original full history is reconstructed at each checkpoint; recorded
assistant responses are teacher-forced, not the actual preceding generated
answers. Each trajectory is independently primed. Alternate F/O order by
repetition and episode. One repetition is 74 requests (24 primes, 50 warm);
two repetitions are 148 requests. Register immutable fixture and executable,
model, engine, runner and dependency hashes before network inference. Preserve
prior reports and use new exclusive output paths. The shadow executable input
is bounded to three sequences of up to 7168 nonnegative int32 token IDs.

All rendering, native O preparation and verification, and completion wall time
are included in F/O request latency. Post-request shadow evaluation is timed
separately and excluded from those latencies. It may still affect subsequent
system load. Report cold primes and warm requests separately, as well as total
prompt, reused and processed token counts, strict and separate yes/no formatting
diagnostics, median/p95 request latency, paired episode latency, and conditional
shadow verdicts. Strict scoring is unchanged; exit code 1 can represent a
strict-answer mismatch even with complete execution. No timing-based performance
claim for the hypothetical C arm is permitted.

Offline tests use fake responses with actual native compiler, verifier and
cache policy calls. They are not real-model evidence. Next gate: real sequential
F/O observations, then a source-backed, reserved-slot adapter with exact cache
identity and an atomic dispatch contract before any live C decisions. No
independent held-out dataset, automatic extraction, or llama.cpp integration
is provided by this increment.

## v0.8.7 pinned-server preflight correction

The first real v0.8.6 campaign stopped before inference. The actual Windows
server (reported build `b10068-571d0d540`) returns
`default_generation_settings.params["speculative.types"] == "none"`, not the
legacy `default_generation_settings.speculative` Boolean in the documentation
example. The live `/slots` response is a JSON array containing slot 0 with
`n_ctx=8192`, `speculative=false` and `is_processing=false`. PowerShell's
`ConvertTo-Json` representation of the collection is not the wire contract.
The corrected preflight checks both endpoints, the reported pinned build,
model path, awake state, slot count and idle non-speculative slot identity.
Missing or incompatible evidence fails closed. The HTTP transport accepts an
array only for GET `/slots`; other existing response contracts are unchanged.
These are observations, not a lock, exact cache snapshot or binary attestation.
Preflight contract/transport failures now produce a zero-request failure report
with the registered manifest identity, without starting the campaign. Offline
regressions cover the observed schema, incompatible types, busy slots, wire
response shapes and no-dispatch failure reporting. Fresh registration is
required because runner, transport and package version identities change.
No scoring, fixture, cache-work formula or live dispatch rule is changed.
