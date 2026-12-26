# D6b-b diagnostic: measured cache work (0.9.6)

D6b-a Windows operator report: 207/207 CTest tests, six focused tests,
3000 coupled suffix comparisons, 90 native recovery paths, installed consumer
passed. Historical audit: eight candidates, zero strict savings over all
allowed shared suffixes. The six in-place restoration branches cost 12, 31,
12, 55, 12, 31 additional prior-only new tokens versus full context.
The original D6a gated and authorized dedup trajectories are identical.
These are development results, not real cache measurements.

Decision: before expanding the same shadow workload, measure the unresolved
cache and restoration question on the registered development fixtures. This
is an initial D7-style diagnostic brought forward; D6b-b workload expansion,
historical compiler comparison, independent held-out qualification and
live dispatch integration remain open. A tie with authorized dedup is not
an optimization advantage. No new core algorithm is introduced.

## Registration and design

Use the exact D6a historical JSON, original v0.9.4 trajectory executable,
v0.9.5 restoration executable, pinned llama.cpp binary/revision and model
bytes. Validate the historical registered file digests and replay the entire
report with its original executable. Re-render/re-tokenize every historical
manifest using the actual server, require exact canonical report equality
before any completion, and independently replay native local restoration.
A successful preflight does not establish atomic dispatch, actual KV token
identity, or exclusive slot ownership. The operator must dedicate the
single-slot local server to this run and use the prior pinned flags. The
server paths and reported build/settings must match the historical record.

Run 18 four-checkpoint trajectories (72 requests): six full, six gated,
and six restoration branches. Dedup and gated must have identical manifests
and tokens or the diagnostic rejects rather than collapsing different arms.
Alternate full/gated order by episode; restoration arms follow both (not a
fully counterbalanced latency experiment). Every trajectory starts with
cache_prompt=false and uses true thereafter. No completion retries. Use
temperature zero, paired fixed seeds, 32 generated-token limit. Forward
exact precomputed token arrays, not new online decisions. Restoration
switches to the full prompt in place of the next request and retains full
history thereafter; real fencing, engine clearing and retries are absent.
Teacher-forced histories retain the registered assistant answers even when
model outputs differ. Do not describe this as free-running conversation.

Record reported cached and processed token counts, check their sum and
cold reuse, record generated count, actual response, strict case-folded
answer match (length stop fails), prefill/generation timings, completion
wall time, and conditional cache-bound consistency for each step. Report
new strict errors relative to full and each restoration branch's paired
processed-token deltas. Cache bounds assume prior submitted prompt retained
plus <= previously reported generated count; a violation falsifies that
assumption for that observation, not necessarily an engine defect. These
are server-reported metrics, not exact resident cache token IDs. A valid
length stop is an incorrect answer rather than a protocol exception.
A malformed response stops the campaign without retry and writes completed
rows, attempted count and error (unless writing itself fails). Postflight
checks source artifact identity and server state; no completed qualification
on failure. Output is exclusive-create, not crash durable.

Timings exclude the precomputed planner, renderer and verification costs;
no net end-to-end speedup can be inferred. No independent test population,
statistical latency claim, semantic equivalence guarantee, superiority to
simple dedup, or production authority. This experiment only resolves part
of the observed cache-work uncertainty. Compare measured processed work and
quality before committing resources to further expansion.
