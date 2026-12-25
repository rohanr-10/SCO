# Phase 8.4.2a — registered development replay (v0.8.3)

This is the first vertical slice of the Phase 8.4.1 draft protocol, not a
completed Phase 8.4 qualification. No production core source or public API
changes. The benchmark is opt-in (`SCO_BUILD_BENCHMARKS=ON`).

## Fixed typed registry and corpus

`benchmarks/replay_cases.cpp` defines six internally authored short episodes,
three chronological checkpoints each. All are synthetic, mixed system/user/
assistant roles, with consecutive user statements where appropriate. Source
IDs are stable; subsequent histories extend the original immutable transcript.
The native fixture generator appends checkpoint batches through `History`,
annotates declared full-span facts/preferences, resolves slots via the existing
compiler, and checks exact source partition and evidence. The trusted registry
is compiled in; arbitrary text or caller-supplied omission grants are not
accepted. The CLI selects an episode/checkpoint and lab token counts only.

| Episode | Checks | Authorized omissions by checkpoint (zero-based) |
|---|---|---|
| repeat | project, attribute, current value | 0: none; 1 and 2: source 2 witnessed by 3 |
| update | project, current value, old value | 1: source 2 replaced by 3; otherwise none |
| scope | two distinct projects | none |
| history | repeated statements, historical count | none |
| dependency | preference, emphasis, first occurrence | none; explicit pins and prerequisites |
| ordinary | unique facts, missing budget | none |

The driver independently checks the declared omission IDs, roles, suffix,
source preservation, witness retention, pins and dependencies before inference.
Fixed negative probes check protected/dependency grants, stale revision,
tampered candidate and unsupported tool/structured inputs. The latter are
core rejection tests, not live tool or multimodal forwarding qualification.
The 18 checkpoints are not independent samples; they form six related episodes.
Only three checkpoints have authorized omissions. Earlier assistant replies
are pre-authored and may expose information used by later queries. This is a
small development smoke corpus, not an independent or representative evaluation.
The intended 60-episode development corpus, 300-episode holdout, long-context
length strata and external datasets have not been constructed or registered.

## Registration and execution

Build with the benchmark option. Before inference, run `run_replay.py` with
`--register-only --manifest out/<new>.json` and the required identity/settings
arguments. The manifest contains all source messages, scope/slot declarations,
annotations, grants, dependencies, expected answers, and hashes of the fixture
executable, driver, HTTP helper, engine binary and model file. `--source-tree`
and `--engine-revision` are operator-verified values; `--server-config` is
operator-recorded. Use an unchanged build and file paths when executing with
the same arguments minus `--register-only` plus `--output out/<new>.json`.
The driver regenerates the manifest and checks canonical equality before
inference. Existing manifests/results are never overwritten. The hashes do
not remotely attest the running server binary or its configuration. The server
must be dedicated, local-only, one slot, matching the recorded binary and
model, with no other traffic or model/configuration changes. The driver checks
observed model path and cold cache counters; it does not prove physical cache
state or guard against an adversarial local server.

Only F (full context) and O (trusted, cold SCO) are executed in this slice.
For each episode, replay checkpoints in order independently for each arm, with
balanced alternating arm order across episodes/repetitions. Teacher forcing
means generated outputs are scored but never fed into later turns. Every O
request reconstructs and audits the native candidate; eligible candidates are
rendered/tokenized with the same model then passed through `verify_candidate`
using trusted lab assertions for template/task/no-reuse policy. No grants or
no token savings means the original is forwarded. Candidate literal-render
rejection is logged with original fallback; invalid original, gate mismatch,
or invalid completion stops the campaign with a partial error report. The
literal longest-first scan detects missing/duplicated/reordered fixture text;
it does not fully validate role delimiters or chat-route parity. All generated
answers use native token-array `/completion`, temperature zero, seeds 8401+i,
128 output-token cap, `cache_prompt=false`, actual reported full prompt work
and zero reused tokens. Reaching the output cap is a protocol failure. The
8192 context setup reserves margin by limiting prompt to 7168 tokens. No
truncation of the full baseline. Actual pinned model/template compatibility
requires a live run.

`--repeats 1` is a 36-request smoke campaign; `--repeats 3` is 108 requests
(54 matched pairs). The manifest pins repetitions; create a separate manifest
for another configuration. Result exact-match uses strip and casefold, no
semantic keyword scoring. Report all planned/completed counts, approved and
fallback paths, paired correctness, pooled input token reduction and measured
trajectory totals. Per-request wall time starts before native candidate
reconstruction in O, includes subprocess, rendering/tokenization, verification
and completion; F starts with the already available full transcript. Offline
registration, model loading, human annotation, and report writing are excluded.
A strict pilot gate is not a statistical noninferiority or utility gate.

## Remaining research

Expand and separately register the 60-episode development set before the
planned larger evaluation. T/D simple competing baselines, A automatic
extraction/authorization coverage, warm replay C, independent holdout, external
corpus licensing, chat-route parity, TTFT, peak memory, calibrated cache cost,
performance confidence intervals and actual coding tasks remain open. Do not
infer a real-world performance improvement from this smoke corpus or use its
trusted grants as production authority. No automatic semantic transformation
or upstream integration has been added.
