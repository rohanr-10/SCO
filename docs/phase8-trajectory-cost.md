# Phase 8.4.4c-a — trajectory cost analysis (v0.8.8)

## Motivation and registered evidence

The v0.8.7 development diagnostic completed 148/148 requests, including 100
warm requests. F/O had 72/74 strict and 74/74 formatting-diagnostic correct
answers each; strict qualification failed. Observed prompt counts were
14,546/13,894, newly processed counts 5,216/6,806, and warm processed counts
1,230/3,096. The measured O trajectory was slower overall (27.59% more
aggregate latency). The conditional observation gate passed, not live cache
qualification. Operator-provided per-checkpoint audit reconciles the 1,590
additional processed tokens: -276 cold savings, +140 immediate warm penalties,
+1,726 subsequent restoration penalties. The observed pattern repeated twice;
these are not independent episodes. The source report is retained unchanged.

The problem is not novel in general: [TokenPilot](https://arxiv.org/abs/2606.17016)
addresses prefix continuity and eviction scheduling; [Don't Break the Cache](https://arxiv.org/abs/2601.06007)
studies prompt-cache control for long-horizon agents; [An Empirical Cost
Attribution of Context-Compression Gateways](https://arxiv.org/abs/2609.22114)
distinguishes single-shot compression from multi-turn costs. These reports
motivate investigating trajectory cost, not claims that SCO reproduces their
methods, results, novelty, or quality. API-priced caches are not the same as
our isolated local slot. No upstream change is justified by these results.

## Conditional mathematical model

At checkpoint t, choices are the full rendered token sequence F and, only
when native authorization and a strict token saving exist, the O sequence.
The cost interval for a transition from the preceding submitted prompt R to
P uses the existing sequential diagnostic's `reuse_bounds` with g=128 (the
registered generation budget). At the cold start both reuse bounds are zero.
We assume exact retention of the prior submitted sequence, followed by an
unknown suffix of at most g tokens; isolated prefix reuse, no other cache
reuse, eviction, position shift or competing client; at least one token
processed. Let L and U be the lower and upper reuse bounds. New prompt work
lies in [|P|-U, |P|-L]. Hypothetical schedules cannot borrow the actual
sampled suffix or its length from a different trajectory. The wide intervals
are intentional. They are conditional, not evidence of actual cache ownership.

The sum of transition lower/upper costs bounds each fixed schedule under these
assumptions. A layered directed acyclic graph has at most two states per
checkpoint (the previous F/O choice). A dynamic program minimizes the sum of
lower costs and, separately, the sum of upper costs. The recurrence is
D_t(a)=min_b(D_{t-1}(b)+cost_t(b,a)), with a cold-start state. Tie-break by
fewer O choices and then lexicographic path (F before O). The graph examines
at most four transitions per layer, each prefix comparison linear in token
length; bounded path tuples add quadratic worst-case copying in horizon.
The two optimal paths are separately reported; neither is necessarily the
actual optimal inference trajectory. They use future checkpoint knowledge,
which cannot be used as a live online decision. They do not predict latency,
decode cost, memory bandwidth, model accuracy, or full-system speedup.

Five causal shadow schedules are compared: full, always eligible, cold only,
greedy dominance (candidate upper work strictly below full lower work), and
restoration reserve. The last adds len(F)-LCP(F,O) to candidate upper work
before the strict comparison. It is a deliberately conservative *heuristic*
charge for current divergence, not a proven bound on arbitrary future work.
No future data enters any of these five decisions. In particular cold-only
can be bad if omitted evidence must be restored. A fixed future-blind rule
cannot in general optimize both a future stable-compression trajectory and
one requiring a full-history restoration when their first decision is the same.
No policy is enabled for live requests. Identical modeled paths have zero
modeled delta; other comparisons report a conservative independent interval
[policy lower - F upper, policy upper - F lower], not a probability interval.

## Reconstruct, then analyze without inference

The old result contains counts, not full token arrays. Capture reconstructs
all 37 full prompts and 10 authorized candidate prompts using the **original**
v0.8.7 native binaries, model and engine binary. Recreate and compare the
historical manifest, including registered source/engine identities, all
runner and dependency hashes and immutable fixtures, before contacting the
server. Use existing v0.8.7 server preflight before and after capture.
`/apply-template` and `/tokenize` only; 47 renders for this corpus; native
candidate eligibility checked via the actual verifier. No `/completion`.
Do not run other clients during capture. Existing preflight is observational,
not an atomic lease. Operator must run the same dedicated server/configuration.
The reconstructed arrays are not cryptographic proof of historical arrays.

Reconcile every historical row against reconstructed prompt lengths, native
eligibility, original length, prime/warm flag, token accounting and the exact
historical conditional reuse bounds (using the observed generated counts for
that historical path only). Check complete unique row coverage, manifest
identity and historical aggregate totals. Reject mismatch rather than silently
changing fixtures or selecting only favorable runs. New token catalog and
analysis paths are exclusive. Inputs limited to 8 MiB each, tokens 7168 per
sequence and at most 256 checkpoints per evaluator call. Offline analysis can
be repeated from the stored catalog without the model or server; catalog
hashes detect accidental drift, not malicious rewriting of the entire file.
The old report remains measured evidence and is reported separately from one
modeled repetition; never multiply simulated paths into measured outcomes.

Example (paths are placeholders for the operator's existing artifacts):

```
python -B benchmarks/run_trajectory.py --capture --manifest OLD_MANIFEST \
  --historical-report OLD_REPORT --catalog NEW_CATALOG --output NEW_ANALYSIS \
  --exe ORIGINAL_REPLAY_EXE --shadow-exe ORIGINAL_SHADOW_EXE \
  --model-file GGUF --engine-bin LLAMA_SERVER
python -B benchmarks/run_trajectory.py --manifest OLD_MANIFEST \
  --historical-report OLD_REPORT --catalog NEW_CATALOG --output ANOTHER_ANALYSIS
```

Tests compare the dynamic program with enumeration over 1,000 seeded small
trajectories (both cost endpoints), include stable and restoration examples,
verify causal prefix decisions, and exercise actual native authorization with
fake template/tokenization, report/corpus checks and no-network offline mode.
Fake token arrays are not real-token performance evidence. No production C++
API or core algorithm, old sequential runner, corpus or scoring rule changes.

Next gate: examine actual tokenizer-derived path intervals and determine if
any proposed online schedule merits a real sequential trial. If even the
conditional oracle cannot improve F materially, investigate alternative
candidate representations or longer independent workloads rather than forcing
compaction. Exact cache ownership, generation-aware state and atomic dispatch
remain prerequisites for live authorization. Independent extraction and semantic
qualification remain open.
