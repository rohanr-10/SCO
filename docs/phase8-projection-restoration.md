# D6b-a — offline restoration and shared-suffix audit (0.9.5)

Baseline `84af806e86162cdb25d3866f3eeb8d2c3aea5c7b`. Operator's D6a
Windows report: 206/206 CTest tests, 6/6 focused tests, 90 native manifest
comparisons and installed consumer pass. Actual-token development capture:
6 episodes, 24 checkpoints, 8 selected, 0 sufficient suffix-safe selections,
16 no-new-omission steps. Full 3984 prompt tokens and 1458 prior-only new
tokens; simple dedup and gated each 3258 and 1095, respectively (18.22%
and 24.90% reductions). Both projected paths tie; neither demonstrates a
computational advantage over authorized dedup. Conditional trajectory delta
interval [-909,546] crosses zero. Zero generation and no live authority.

## Offline historical identity

This increment reads the existing D6a result, rather than re-running the
model. It binds registered source tree, engine revision, model digest,
fixture registry, tokenizer parameters, date, original runner file digests
and original native executable digest. Keep the old executable unchanged.
Replay every recorded renderer/tokenizer response through the original D6a
capture protocol, independently regenerate all native manifests/gates and
require exact canonical equality of the entire report. Reject inconsistent
identical manifests, prompt-envelope errors, mismatched token arrays, totals
or policy selection, duplicate JSON keys and excessive input. This checks
internal consistency and registered local provenance, not authenticity of
historical server output; a consistently forged token catalog is not ruled
out. No model, engine, or network requests are made. The new native binary
performs the local recovery tests. Output is exclusive-create, not crash
atomic; digests identify inputs and audit implementation.

## Exact coupled local work difference

For a fixed preceding prompt K and one shared unknown suffix s of length
0..G, let W(P,K+s)=|P|-min(LCP(P,K+s),|P|-1). For each selected step compute
min/max of W(candidate,K+s)-W(retain-new,K+s) over all s. It suffices to
consider the empty suffix and each prefix of each prompt continuation after
K, truncated to G, if K is a prefix of that prompt. For an arbitrary s,
truncate it at the maximum matching continuation length of either prompt;
this leaves both capped LCPs unchanged. If neither matches, empty suffices.
There are at most 2G+1 suffix candidates; G=128, prompt length <=7168.
This exact *conditional* local difference can be sharper than separately
subtracting bounds. It is not the same as sufficient reuse dominance in D6a:
a candidate may have strictly less work even if some suffixes would give it
less reuse. Conversely zero suffix-safe selections alone do not establish
regression. Do not infer actual suffix distribution or cache residency.

## Restoration stress

For each checkpoint with prior omitted deliveries, branch from the exact
historical gated path, invalidate after admitting the current batch, reject
an unconfirmed recovery, then perform a local
full rebuild using abstract confirmation flags. Native probe checks full
source bytes/order, dispositions, stale plan/proof rejection and disabled
projection, including a future retain-only admission. No actual IO is
performed. Model the recovery request as the full-history prompt of that
checkpoint and use full history thereafter; these exact token arrays were
already captured by D6a. There are six such branch points in these fixtures.
The restored arm uses its own preceding gated prompt until the switch. No
extra inference request at a checkpoint, retry cost, cache clearing cost or
fence latency is included. This models a full restore *in place* of the next
request, not every recovery deployment. Compare with full and gated
trajectories; also estimate a late-switch diagnostic that uses full until
that checkpoint and the existing projected prompt path thereafter. The
latter is not the historical compiler or an authorized execution policy.
All trajectory delta intervals subtract independent aggregate bounds, so
may be loose even for identical segments; not confidence intervals.

## Boundary and next gate

D6b-a is a focused audit of six existing authored development episodes.
It adds no production core behavior. The local recovery proof flags are
simulation inputs and cannot authorize real execution. No actual prefill,
latency, quality, new model compatibility, or generalization is established.
D6b-b remains: larger registered diverse workloads, real historical-compiler
comparison, independent held-out fixtures and restoration/recall controls;
D7 requires real inference and actual cache-work/quality measurement. Do not
repeat identical cold tests or claim superiority over simple dedup from ties.
