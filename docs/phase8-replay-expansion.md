# Phase 8.4.2b — development corpus expansion, first increment (v0.8.4)

## Pre-expansion diagnostic

Operator-reported v0.8.3 three-repeat campaign: original registered corpus
`53658f826614147ba4bb2e5c8c97ae7fddf393960c02fd473fa4a6b86b6775f6`;
manifest `469f90636c446f376f24533f006d538bab090e4d14414fd17672c40bf4d7ce17`.
108/108 exact answers, 54 matched pairs, nine approved forwards, no new
errors or candidate rendering rejections. These were repeats of the same
six episodes, not independent examples. Pooled token savings 1.6054%.
Summing reported trajectory totals gives F 155878.1472 ms, O 154350.1611 ms
(0.9802% reduction); eight of 18 trajectories are faster, and the median of
paired trajectory percentage reductions is -0.5386%. The earlier single
repeat had anomalous timings; preserve both reports. Neither proposed
utility target is met. No request-level p95 or timing attribution can be
inferred from the supplied trajectory summary. No held-out claim is made.

## Scope and registry

The original six episodes and their 18 checkpoint fixtures are unchanged;
the offline test checks their canonical digest against the prior corpus.
Six additional internally authored synthetic episodes exercise longer
mixed-role histories with variable checkpoint counts and multiple omissions.
The full development registry is 12 episodes and 37 checkpoints, a first
increment rather than the proposed 60-episode corpus.

| Episode | Checkpoints (source prefix lengths) | Authorized omissions (zero-based checkpoint) |
|---|---|---|
| incident | 8, 10, 12 | 0: 2 -> 4 replacement; history restored thereafter |
| build_report | 10, 12, 14, 16 | 0, 1, 2: 2 -> 6 repeat; restore at 3 |
| event_plan | 10, 12, 14 | 0, 1: 2 -> 6 and 4 -> 8 repeats; restore both at 2 |
| release_constraint | 10, 12, 14 | none; repeated constraint and explicit dependency |
| shipping_chain | 10, 12, 14 | 0: 4 -> 6 replacement, retain 2; restore 4 at 1 |
| conflicting_reports | 10, 12, 14 | none; unresolved disagreement and missing reference |

Overall ten authorized candidate checkpoints (12 omission events) and 27
no-grant checkpoints. Authorization is hand-authored for each query. Every
candidate is reconstructed from the complete immutable transcript, not from
the prior reduced prompt. The repeated build configuration is a whole-message
compound fixture label, not evidence of automatic fact segmentation.
Historical questions use teacher-forced transcripts, which may contain
previous assistant answers and clues. No general semantic equivalence claim.

The Python audit checks independently registered checkpoint lengths and
exact omission/witness/reason triples, alongside existing protection and
partition checks. New offline tests cover prior corpus identity, restoration,
all fixture rendering in a fake transport, and witness/reason tampering.
Offline rendering is not actual llama.cpp template qualification. The core
and public API are unchanged; CMake package version increases.

## Execution and boundaries

Use the same pinned model, engine, no-reuse configuration and scorer as
v0.8.3. Build with SCO_BUILD_BENCHMARKS=ON; register a new manifest before
each experiment and keep old reports. One repeat executes 74 requests;
three execute 222. A complete report contains every planned request.
Candidate template rejection is logged fallback, not approval. These
expanded histories are not yet validated against planned token-length strata.
Do not pad or select the corpus based on observed speedup.

This remains a cold F/O development diagnostic. Longer context strata,
external data, competing baselines, automatic extraction, live cache-state
contracts, warm replay, independent holdout, and performance confidence
intervals remain open.
