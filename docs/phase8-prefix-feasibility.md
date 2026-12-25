# Phase 8.4.4d / v0.8.9 — bounded prefix feasibility (D1)

**Development only.** This increment exhausts the already authorized omission
subsets of the fixed 12-episode corpus. It does not authorize new omissions,
modify production core APIs, implement ingestion-time projection, or forward
any prompts to a model. The compiler and verifier are unchanged. The fixture
adapter adds `emit_subset NAME CHECKPOINT MASK` and `assess_subset NAME
CHECKPOINT MASK FULL_TOKENS SUBSET_TOKENS`; a nonzero bit mask selects existing
registered grants in their original order. Invalid masks and failed structural
checks stop the experiment. Ordinary emit/assess and corpus identity are unchanged.

## Finite search contract

For n registered grants, evaluate all 2^n-1 nonempty subsets, not arbitrary
source deletions. Limit n to four, at most 128 subset attempts per campaign,
256 checkpoints per modeled trajectory, 16 alternatives per checkpoint and
7168 tokens per prompt. This corpus has 37 originals, 10 all-grant subsets,
and four proper subsets (14 total). There are 51 renders if all checks succeed.
Each subset must pass native compilation, exact source partition verification,
retained protected sources/dependencies/witnesses, and rendered token-count
gating. A shorter token array is necessary for admission to the model. A
failed render/native contract aborts instead of silently narrowing the search.

## Conditional prefix test

Let F and Q be full and candidate prompt token arrays. For a previous prompt
P followed by unknown generated suffix Z of length at most g, assume the entire
P remains resident and only the common prefix is reusable. Reuse is
min(LCP(prompt,P||Z), len(prompt)-1). Let U be the upper reuse bound of F and L
be the lower reuse bound of Q from the v0.8.8 conditional cache model.

A sufficient condition for Q to save newly processed tokens for every allowed Z
is len(Q)<len(F) and either L>=U, or both len(Q)-1>=U and LCP(F,Q)>=U. In the
second case Q matches every token that F could reuse and has enough tokens to
retain that reuse after the final-token cap. The condition is sufficient, not
necessary. A true predicate is conditional, not evidence of actual KV state.
The cold case has U=0. This does not imply later savings or lower wall latency.

## Trajectory comparison

For each checkpoint, the graph contains F and the admitted subset masks S1..S15.
An edge from a preceding choice to a current choice has the v0.8.8 lower/upper
new-token cost bounds; the initial edge is cold. The DP minimizes each endpoint
separately, ties by fewer candidate selections then lexicographic path. Compare
restricted F/all-grant oracles against expanded oracles and the full baseline.
An additional one-step diagnostic chooses the prefix-safe alternative with
minimum upper-bound work, then shortest length, then lexical ID. It accesses
only the current alternatives and preceding selected prompt. It is not an
online dispatcher and can incur restoration costs. Record all candidate edges,
including those from full and alternative prior prompts. Report conditional
cost-difference intervals, not a confidence interval or latency prediction.

## Historical identity and execution

`run_prefix.py` requires the original v0.8.7 manifest, completed sequential
report, v0.8.8 token catalog, original replay/shadow binaries, pinned model and
engine binary, and new v0.8.9 replay binary. Recreate the original manifest,
reconcile historical counts, compare new native registry, recapture every full
and all-grant token array and compare exact arrays against the old catalog.
Check idle server properties before and after capture. A local HTTP server is
not an atomic cache authority. Keep all historical artifacts. No completion
requests are made. The output records chosen paths, candidate transitions,
subset evidence, token arrays for admitted choices, input digests and scope.
Digests bind data but are not signatures or independent runtime attestation.

## Date-pinning correction (v0.8.9.1 evaluator)

The December 26, 2026 diagnostic observed 0/47 exact recaptures with the
server default and 47/47 with `chat_template_kwargs.date_string` set to
`25 Dec 2026`. Llama 3.1 rendered a different date in its system header.
The prefix CLI now requires `--template-date "DD Mon YYYY"` (English,
valid calendar date) and injects that value on every `/apply-template`
request, including proper subsets. It does not alter tokenizer inputs,
rewrite rendered prompts, or relax any historical equality check. A server
that ignores the override and returns different tokens still fails closed.
The v2 output records requested template arguments and successful historical
token comparisons. Historical artifacts remain unchanged. This is a scoped
prefix-evaluator correction, not general template attestation or a retrofit
of older runners. The native library and existing binaries are unchanged.

## Decision gate

If expanded oracles yield no improvement, close this finite candidate-space
branch on the registered corpus, not the entire research area. If they improve,
inspect each selected mask, semantic authority and restoration cost before
separate inference and held-out qualification. Do not fit a deployment policy
to these authored examples. Ingestion contracts, structured/tool input,
projection lifecycle, automatic semantic extraction and live cache authority
remain separate open work. A simulated protocol pass is not inference evidence.
