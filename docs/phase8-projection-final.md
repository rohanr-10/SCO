# D6b-b2: final bounded development comparison (0.9.8)

## Scope freeze and prior evidence

The operator reported v0.9.7 Windows 209/209 tests, eight focused tests and
567 independent manifest comparisons. The expanded actual-token run reported
nine episodes, 54 checkpoints, 22 selections and 32 retain-only checkpoints.
Full prompt tokens 10808, authorized dedup and gated both 8534 (21.04% lower).
Prior-prompt-only modeled work 2858 vs 2060 (27.92% lower), not measured
inference. Zero distinct dedup/gated manifests, zero selected candidates with
strict savings for every modeled shared suffix, zero completion requests.
The actual expanded artifact remains on the operator machine. The v0.9.7
installed consumer check was not supplied. The previous measured development
run (0.9.6) showed one new strict-format error and six costlier restoration
paths. Keep the strict scores and the original evidence immutable.

This increment closes the development comparison without adding more authored
workloads or changing the native core. It tests the limited value of the
existing gate, not a new semantic algorithm. No historical compiler merge:
that algorithm consumes different host-granted replacement and whole-message
omission contracts. Combining them without a common verified contract would
confound the comparison and reopen research indefinitely.

## Structural result (restricted contract)

For collision-free input with fixed host authorization and omission-safe
envelopes, define an eligible key as all identity, role, payload, metadata
and authorization fields required by the planner. The first eligible delivery
of a key must be retained; each later eligible identical delivery has that
retained witness. Protected/ineligible deliveries are never omitted. By
induction over source order, always accepting the structural projection and
retaining the first eligible delivery per key produce the same visibility
manifest. When the gate rejects, SCO can retain extra deliveries, but it
cannot omit more deliveries than this authorized dedup policy. This is a
structural result under the restricted contract, not semantic equivalence of
arbitrary human messages. On the registered corpus both paths are identical.

The separate value of the gate is conditional computational abstention. With
original O, candidate C and exact isolated resident sequence R, define
W(P,R)=|P|-min(LCP(P,R),|P|-1). The existing gate demands shorter C, strictly
lower W and no loss of reusable prefix. It can therefore reject a shorter
candidate which would require more work than O. This is a local property,
not a trajectory guarantee or measured inference superiority.

For each selected checkpoint use captured token arrays, prior submitted
prompt and the existing bounded hypothetical shared generated suffix family.
Enumerate continuation prefixes to recover a concrete maximizing witness;
verify its exact work delta and require the native gate to reject every
strictly costlier candidate under that *asserted* resident sequence. This is
not proof those suffixes were generated or resident. It shows conditional
safety behavior beyond always-omit dedup, not actual cache authority.

## One measured campaign

Run `run_projection_final.py` against the original expanded artifact and
its **original v0.9.7 executable**, preserved without rebuilding. Verify
historical registration, exact executable/model/engine/runner file hashes,
replay the complete historical report against recorded transport and native
code, and recapture exact live renderer bytes and tokens. The historical
hash is recorded, not authenticated by a signature. Only the operator can
attest exclusive use of the single-slot pinned server. No atomic cache or
engine attestation is available.

* Full, typed authorized dedup and gated are compared on the same 54
  registered checkpoints. Identical dedup/gated **entire episode prompt
  paths** share a single inference run; otherwise use separate arms.
  108 completion requests on the existing equal paths, hard cap 162.
  Alternate arm order; cold first request per arm, warm subsequent requests;
  same checkpoint seed, temperature zero, 32-token generation budget.
  Teacher-forced history, not free-running conversation.
* Strict trimmed case-folded exact answer scoring with length stops rejected.
  Secondary rule fixed before generation: exact value with at most one
  optional terminal period. This is only punctuation tolerance, not a
  semantic judge. Raw outputs are preserved for review. Never replace strict
  scores with the secondary result.
* Independently measure the preparation cost of each arm with the same
  checked renderer (double render/token capture). Full and simple dedup
  build direct Python manifests from bounded prefixes. Gated uses native
  process launches, replay/manifest checks and candidate assessment. Include
  render/HTTP overhead; reuse identical renders within a checkpoint. Rotate
  preparation order. Record manifest, render, gate, total preparation times.
  These measure the diagnostic harness, not intrinsic C++ algorithm costs.
  Preparation happens before inference, so its sum with completion time is
  a diagnostic separate-phase sum, **not** a directly measured end-to-end
  online latency. No claim of speedup after production overhead.
* Report submitted/processed/cached/generated tokens, prefill, generation and
  completion wall times, strict and period-tolerant scores and cache bounds.
  Preserve partial generation failure and postflight drift as incomplete.
  A successful process exit means campaign completion, not qualification.

## Fixed development decision

If all dedup/gated paths share inference, return `no_go_identical_paths` for
the claim of a distinct, empirically superior optimizer. Shared rows are
aliases, not independent samples; equal scores and times are by construction.
If paths differ, require no cache-bound violations, no new strict errors vs
full or dedup, and fewer measured processed tokens than dedup; otherwise
`no_go_development_gate`. A pass is `conditional_independent_review_only`,
not approval for integration. These are proposed conservative development
criteria, not a statistical noninferiority result. Separate-phase latency
cannot qualify end-to-end performance. No live dispatch authority in any case.

After this campaign do not grow the development corpus again to seek a pass.
If the distinct-optimizer gate fails, close this restricted research track
with a negative result for superiority; optionally release the owned history,
structural dedup and conditional evidence gate as an experimental library,
with accurate limitations. Independent inference qualification and native
integration of a distinct optimizer are conditional on new evidence, not
mandatory deliverables regardless of the outcome. Broader semantic extraction
and unrestricted language compression remain unqualified.
