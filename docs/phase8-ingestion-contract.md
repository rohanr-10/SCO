# Phase 8.4.4d D2 — ingestion-time projection contract (draft 0.1)

Status: proposed contract for the next implementation. Documentation only;
no new omission authority, production API, runtime behavior, or live dispatch.
Working name: prefix-stable semantic projection (PSSP). No novelty claim.

## 1. D1 exit decision

Operator report `out/phase8491-prefix-results-20261226-001421.json` (console
summary supplied, raw JSON not independently inspected) records historical
identity verified with `date_string = 25 Dec 2026`, 14/14 subsets admitted,
four proper subsets, 20 warm candidate transitions, 10 conditionally prefix-safe
transitions, zero prefix-safe transitions from a full predecessor. Both
expanded endpoint oracles select zero candidates; full and expanded paths
have lower/upper modeled new-token totals 2018/2642. One-step prefix-safe
policy chooses seven candidates, lowers submitted tokens 7273 to 6985, but
increases modeled new-token bounds to 2770/3287. Its conditional difference
interval is [128,1269]. No new completions; live cache unqualified. The 14
focused date-pinning tests passed on Windows. The earlier 176-test full
Windows regression was on v0.8.9, not the date-pinning revision.

Close finite historical-deletion candidate-space research on this registered
corpus. Retain cold-context and verification primitives. Do not tune the
same corpus further or infer an impossibility for all workloads. Pursue a
separate ingestion contract, rather than weakening compiler grants.

## 2. Restricted information model

Only explicitly host-owned, read-only application snapshots may participate
in D2. A snapshot is a value assertion, not a conversational instruction,
user utterance, tool call/result, action, or new event observation. The host
must explicitly declare that repeated delivery of the *same immutable logical
snapshot* carries no task-relevant occurrence count, delivery time, emphasis,
ordering, freshness or new assertion. If any of those properties are
observable to the task, preserve the delivery in full. A new version with
identical bytes is not an eligible repeat. No lexical inference of authority.

A logical snapshot identity binds the authenticated application origin,
session, authorization domain, scope, schema identifier, object identifier,
and immutable version. A delivery has an independently unique monotonic
source ID. Snapshot bytes and all semantically relevant metadata must match
exactly; a digest can accelerate lookup but never substitutes for equality.
Identity fields must be length-delimited in any serialized form; no ambiguous
concatenation. Version collision (same identity, different bytes/metadata)
is a conflict and denies optimization, not a replacement. Different origin,
session, scope, schema, object or version cannot witness a repeat. The host
owns authentication and must bind the authorization to the actual task and
complete request. The optimizer is not an authenticator.

Initial supported input is an application-owned, explicitly delimited data
field with a trusted adapter able to render it as inert data in the original
role/authority context. The adapter must prove lossless mapping of all
nonprojectable fields and preserve field order and protocol envelopes.
If the host cannot represent a separate data field without changing message
roles, tool protocol, instructions, or task text, this input is unsupported.
Do not reclassify tool content as user text, strip arbitrary substrings of
human messages, or relax MessageView's existing plain-text validation.
This is a separate experimental typed interface, not a new compiler.cpp grant.

## 3. Two histories and visibility

Let H be the bounded append-only source/delivery log, V the actual committed
model-facing projection, and A the new source batch. Let F(H) be the ordinary
full rendering used as a counterfactual baseline. For a single decision,
B = V || render_full(A) is the no-new-projection alternative; Q is V ||
render_projected(A). The concatenation describes ordered logical fields, not
literal concatenation of token arrays. Render both complete requests with the
same pinned template, parameters, model/vocabulary and special-token policy.
A rendering change can alter even a logically unchanged earlier prefix.

The only D2 candidate operation is suppressing a newly delivered redundant
application snapshot field if its exact earlier witness remains visible in V
(or an earlier retained field of the same batch) and the explicit repeat
contract holds. If a field cannot be omitted without invalidating its envelope,
retain it. No references, summaries, deltas, stale-value suppression, changed
versions, or automatic retrieval in D2. Retain all source deliveries in H,
including omissions, and retain an evidence mapping from every omitted source
to its visible, non-omitted witness and authorization. Witnesses must not form
omission chains. H is never rewritten or silently truncated. If bounded source
retention is exhausted, stop admitting new projections and require the host
resolve retention; do not pretend history was preserved.

Invariant: V contains a byte-exact retained witness in the same authorized
scope for every omitted delivery whose contract is still active. All protected
fields and messages retain exact source bytes, role, authority and order.
The set of logical snapshot identities and associated values is identical
before/after projection of a valid repeat batch. This is a structural
property for the declared state-only observation model; it is not a claim
about arbitrary human questions or model outputs. For ordinary conversations,
structured/tool inputs without an approved adapter, missing or revoked
contracts, ambiguity, or unavailable witnesses, do not project.

## 4. Lifecycle boundary (D3 prerequisites)

A plan binds session identity, source and projection revisions, exact input,
policy version, model/template settings and witness evidence. Prepare is
read-only. A subsequent commit records only the plan actually forwarded and
its matching generation/dispatch receipt, at most once, with revision checks.
A failed or ambiguous send must not commit an assumed candidate. A repeated
retry must be idempotent; stale plans cannot overwrite newer state. D3 must
specify recovery, receipt authority, invalidation, concurrent ownership and
resource limits before runtime implementation. No live side effects in D2.

Loss of witness visibility (truncation, reset, reordering, session switch,
changed authorization, recall requiring occurrences) disables the projection
plan; require complete source restoration/rebuild or explicit failure if
unavailable. Source-store presence is not model visibility. Actual cache
residency is also distinct from V. Preserve unmodified original request for
fallback. Where full restoration cannot fit the context, fail explicitly;
never silently present an incomplete history as full. Restoration may incur
substantial recomputation and must be included in evaluation.

## 5. Computational gate and limits

For a verified isolated prefix K, W(P,K)=|P|-min(LCP(P,K),|P|-1), for
nonempty P. If |Q|<|B| and reused(Q,K)>=reused(B,K), Q saves at least
|B|-|Q| newly processed tokens on that step. Logical append stability alone
is insufficient: compare actual rendered tokens. Unknown cache state cannot
authorize live forwarding. No live authority is available in the current
HTTP experiment. This is a sufficient immediate condition only, not a
trajectory/latency guarantee. Compare the projected trajectory against the
counterfactual F(H) trajectory as well as the local no-new-projection
alternative; include recovery, optimizer, rendering and generation costs.

D3/D4 must freeze concrete limits before implementation: number of sessions,
source/delivery count and bytes, field/key sizes, witness/evidence records,
rendered tokens, equality-comparison budget, prepared plans, and recovery
cost. Use checked arithmetic, validate before allocation, bounded scans or
indexed exact lookup, deterministic order, no unbounded retry or external
model call. Inherit existing plain-text caps when those APIs are used. No
claimed RSS or latency bound merely from logical limits. Default disabled;
all rejection paths preserve the original request and commit no projection.

## 6. D2 acceptance and subsequent work

A minimal development fixture must include a repeated immutable app snapshot
with a long payload and a distinct newly arriving protected request. Compare
full history, old historical omission, and ingestion projection over at least
three checkpoints. Include cases for no repeat, changed version with identical
bytes, conflicting payload under same identity, cross-origin/session/scope,
missing or truncated witness, new observation/time/count, instructions embedded
in payload, historical recall, template-induced prefix change, stale plan,
ambiguous send, context overflow, budget exhaustion, and original fallback.
For each valid projection assert structural coverage and exact protected
bytes, not answer equivalence. Use independently implemented finite reference
checks for identity, witness visibility and source accounting. Separate positive
fixtures and adversarial/negative fixtures. Any unapproved deletion is a failure.

Next D3: specify projection lifecycle and bounded state, including preparation,
commit, cancellation, restoration and identity ownership. D4: implement the
separate typed C++20 path and tests without altering the existing compiler.
D5: integrate verification of adapter output and real token arrays. D6: model
and measure entire trajectories, with independently held-out workloads and
no-op cases. D7: test actual inference quality, latency, memory and cache
behavior; compare to exact ingestion deduplication as a simple baseline.
D8: decide integration only after evidence of incremental value over that
baseline. D2 alone does not establish a useful algorithm beyond authorized
idempotent delivery suppression. Do not claim originality, general semantic
compression, or deployability. Future work may broaden the contract only with
new evidence and separate qualification.
