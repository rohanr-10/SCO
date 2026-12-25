# Phase 8.4.3a — comparative development harness (v0.8.5)

## Scope and frozen corpus

This increment compares F (full context), O (trusted-annotation SCO), T
(recency truncation) and D (exact user-message deduplication). It retains the
v0.8.4 corpus byte-for-byte (12 episodes, 37 checkpoints, 10 checkpoints with
12 authored omission grants in total). Its canonical SHA-256 is
`2779641aef2ac163dde1be8dfd0dd4784e4f95cec3d1a1ba8e656f455b803e9b`.
The native registry, core, APIs, and previous replay runner/scorer are unchanged.
These are development diagnostics, not independent held-out qualification.
The previous strict failure (No. vs no) remains in the original report.

## Treatments

F/O call the existing replay implementation. O regenerates and verifies via
native C++ on each request, then uses the original if not authorized or if
rendering/token reduction fails. T computes its budget using the registered
SCO candidate rendered through the real tokenizer; no grants, no reduction,
or candidate render rejection means a full-context target. It removes the
oldest eligible completed contiguous user block and its following assistant
block until the target is reached or further eligible removal is impossible.
Original final four messages, last user, system/developer messages are always
preserved. No splitting turns. A whole turn can overshoot the target. Keep the
best strictly smaller rendered prefix-truncation candidate encountered; if
any candidate render fails, fall back to full. Report actual target delta,
misses and differences between T target and the actually forwarded O length.
T is an oracle-matched comparator, not a claim that a standalone recency
policy knows SCO's token budget. The target render cost is explicitly reported
and included in T's total; do not mistake it for inherent truncation cost.

D removes earlier byte-identical (role, kind, content) user messages, retaining
latest occurrence and all original final four messages, plus every non-user
message. It uses no semantic annotations, and may remove a message needed by
historical or scoped questions. Both simple baselines operate only on these
validated plain-text fixtures; they are NOT proposed forwarding policies.
No semantic pin or dependency labels are fed to the baseline selection
algorithms. T uses oracle annotations only to derive its matched token budget.
Both render full and proposed contexts; no reduction or a candidate-render
failure means forwarding original. IDs, order and bytes of retained sources
are checked. Original render or completion protocol failures stop the campaign
and write partial evidence. Candidate render rejections are explicit fallbacks.

## Execution and scoring

`run_comparative.py` uses the prior CLI flags and separate manifest/report schema.
It freezes the corpus, policies, code/executable/model hashes and settings
before any network request. Registration and execution must agree; new report
paths only. Use the same pinned local server, CPU settings, model, context and
cold cache contract as the original experiment. Four repeats (592 requests)
cover a Williams-balanced treatment order per episode; one repeat (148) is a
smoke diagnostic, not a reproducibility gate. Each repeat uses the same seed
across arms. Pre-authored assistant turns are replayed, not generated history.

Strict match remains strip + casefold equality. A separate narrowly defined
format diagnostic allows exactly one terminal period for yes/no only. This
rule is selected after the prior formatting failure and frozen for this new
development run. It is not a general semantic scorer or independent validation.
Strict failures still yield exit 1, including mistakes by the comparison arms;
inspect per-arm paired errors rather than interpreting exit 1 as SCO failure.

Report all requests, including unchanged contexts, rejections and wrong
answers; paired strict/diagnostic transitions vs F, total prompt tokens,
reduction coverage, source IDs removed, declared pins/dependency prerequisites/
retained grant witnesses lost, and removals outside registered grants. The
latter is an audit signal, not proof that each removal causes semantic harm.
These obligations are authored, not comprehensive. Report total end-to-end
request latency (including native launch, preparation, rendering, verification,
completion); median and nearest-rank p95 request latency; median paired episode
trajectory reduction and total durations. Registration time is excluded;
per-request T target render time is included and separately recorded.
No claim of statistically independent repetitions, production latency, chat
route parity, actual KV-state matching, autonomous extraction or general
semantic equivalence. Larger/held-out datasets, real coding-agent tool traffic,
external compression baselines and warm-cache comparisons remain future work.
