# SCO v0.9.8 — research closure

## Evidence and scope

The restricted prefix-stable ingestion projection development track is closed.
The decision concerns this specific algorithm and workload, not all possible
context optimizers. D7 independent quality/performance qualification was not
performed; D8 is no-go for production integration. Do not expand the same
corpus repeatedly to seek a positive result.

Evidence is operator-reported Windows console output and answer inspection,
not an independently authenticated benchmark report. Raw final JSON remains
on the operator's machine. Preserve it, the prior capture, original native
executables and pinned runner files. Hashes identify bytes, not authenticity.

| Identity | Value |
| --- | --- |
| Measured SCO source tree (before release documentation) | `13215d202625be93795fb8bd6294982a06aabca1` |
| Historical v0.9.7 source tree | `ae610d881b1610265fc7611d60d52d2f7d0fbcf7` |
| llama.cpp revision | `571d0d540df04f25298d0e159e520d9fc62ed121` |
| Llama 3.1 8B model file SHA-256 | `667b0c1932bc6ffc593ed1d03f895bf2dc8dc6df21db3042284a6f4416b06a29` |
| Expanded capture | `out/phase907-expanded-results-20261227-233517.json` |
| Final measurement | `out/phase908-final-results-20261227-235806.json` |
| Final measurement SHA-256 (operator reported) | `e5175175720a52fe9e709af28d3a85dfafbb0365fd459a959f8384bd97010870` |

Windows MSVC 19.44 Release: 210/210 CTest passed (124.62 seconds),
7/7 focused final protocol tests passed (14.377 seconds), installed consumer
configured, linked and executed. Earlier v0.9.7 structural qualification:
209/209 CTest, 8/8 focused tests and 567 native/reference manifest comparisons.
The final experiment used a single-slot CPU server, teacher-forced authored
history, alternating arm order, cold first request per episode/arm and warm
subsequent requests. It used temperature zero and a 32-token generation budget.
The 54 full and 54 shared dedup/gated requests all completed; identical paths
share inference rows by design. There are nine episodes, not 108 independent
observations. No statistical noninferiority or generalization claim.

## Final measured results

| Metric | Full | Authorized dedup | SCO gated |
| --- | ---: | ---: | ---: |
| Requests represented | 54 | 54 | 54 |
| Submitted tokens | 10,808 | 8,534 | 8,534 |
| Processed tokens | 2,815 | 2,018 | 2,018 |
| Cached tokens | 7,993 | 6,516 | 6,516 |
| Generated tokens | 119 | 124 | 124 |
| Strict correct | 47 | 46 | 46 |
| Period-tolerant correct | 54 | 53 | 53 |
| New strict errors vs full | 0 | 1 | 1 |
| New period-tolerant errors vs full | 0 | 1 | 1 |
| Prefill (s) | 103.161798 | 74.517676 | 74.517676 |
| Generation (s) | 8.353779 | 8.876013 | 8.876013 |
| Completion wall (s) | 112.2960971 | 84.0090751 | 84.0090751 |
| Separate preparation (s) | 7.1048832 | 6.7032787 | 12.0555343 |
| Separate phase sum (s) | 119.4009803 | 90.7123538 | 96.0646094 |

Relative to full context, gated reduced prompt tokens 21.04%, processed tokens
28.31%, aggregate prefill 27.77%, completion wall 25.19%, and the separate phase
sum 19.54%. Relative to authorized dedup, the gated phase sum was 5.90% higher.
Preparation includes benchmark subprocess and local HTTP/template/tokenization
costs; it is not intrinsic C++ overhead. The phase sum is not directly measured
online end-to-end latency. Inference equality with dedup follows from shared
paths, not separate replicated measurements.

### Answer discrepancy

The operator's read-only paired audit identified the sole new period-tolerant
error: case `stable`, checkpoint `3`, expected `SQLite`. Full output `SQLite`;
SCO output `The Atlas database is SQLite.` Both stopped at EOS. The latter
expresses the correct value but violates the requested short-answer format.
Retain the original strict and period-tolerant scores. This is retrospective
manual adjudication of the reported discrepancy, not a new registered semantic
metric or proof of unrestricted answer preservation. No new factual error was
identified in that discrepancy.

### Conditional gate and restoration

The expanded capture selected 22/54 checkpoints, retained 32/54, and produced
zero distinct authorized dedup/gated paths. None of the 22 selected candidates
had strict local savings over every modeled shared suffix. The final campaign
constructed 22 resident-sequence counterexamples using captured token arrays;
all 22 were rejected by the native gate (8–14 extra newly processed tokens for
the proposed omission under those asserted states). These are conditional
counterexamples, not observed cache residencies. Zero measured cache-bound
violations do not establish live cache authority or atomic dispatch.

Earlier v0.9.6 experiments found all six simulated restoration trajectories
required more processed tokens than retaining full context from the start.
Restoration was prompt replacement, not verified engine fencing or recovery.
The earlier historical deletion/compiler experiments also exposed warm-cache
regression; they do not justify combining the separate contracts.

## Disposition

- GO: preserve the bounded library, source ownership, structural planner and
  conditional verification as experimental research, subject to owner licensing.
- NO-GO: distinct empirically superior optimizer (`no_go_identical_paths`),
  unrestricted semantic equivalence, autonomous omission of human instructions,
  live cache-aware forwarding and production llama.cpp integration.
- Not qualified: independent held-out workloads, other models/templates,
  production end-to-end performance, durable recovery, engine cache attestation
  and real atomic dispatch. Existing source contracts remain authoritative.

No new development benchmark or algorithm increment is required to document
this negative result. Reopening production qualification would require a new
explicit research decision and evidence, not a relabeling of these results.
