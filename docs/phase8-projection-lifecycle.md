# Phase 8.4.4d D3 — projection lifecycle contract (revision 0.1)

Status: proposed, executable abstract protocol companion; not a production API.
Prerequisite: D2 ingestion contract draft 0.1 and source tree
`b300d2415ddfc5d7ac11b9582e030b15601e1912`. No existing omission grant changes.
D3 separates source admission, planning, delivery and acknowledgement. D4 must
implement and qualify the typed payload and evidence contracts separately.

## 1. State and ownership

One noncopyable, externally serialized session object owns the bounded immutable
source log H and the committed projection V. Session identity is a nonreused
host-assigned lifetime identifier; it is not a user-supplied label. Distinct
sessions must never share witnesses or dispatch authority. The host owns
identity authentication, adapter trust, scheduling and persistence. This
increment specifies in-memory state only; no crash-durability or network
exactly-once claim. After loss of process state, projection is disabled until
an authoritative complete-source rebuild in an isolated/fenced session.

H is admitted separately, atomically, before a plan is prepared. A source batch
is appended exactly once by the host, with unique increasing source IDs, full
payloads, metadata and protected fields. Failed admission changes nothing.
D4 must either reject duplicate IDs or implement byte-exact admission retry;
never create duplicate logical deliveries on transport retry. The immutable
source revision h advances once per accepted batch. V references retained fields
of H and records direct witness mappings for omitted fields. Its covered source
frontier f <= h identifies the last fully accounted source batch; every earlier
field has exactly one disposition. No partial frontier advancement. Projection
revision v advances on acknowledged publication or complete rebuild. H can
contain unforwarded batches (f < h). H is never rolled back on failed dispatch.
Receipt handling never creates new source records; generated assistant output
must be recorded by the host as a later protected source batch before the next
planning step. Host must bind the actual model-facing transcript, including any
assistant continuation, into subsequent adapter and token verification; the
abstract reference does not model that content.

## 2. Read-only prepare and exclusive reservation

A plan covers the complete unforwarded suffix H[f:h], not just the most recent
batch. It binds lifetime ID, h, f, v, next attempt number, exact source and
projection views, proposed disposition and witness evidence, adapter, model,
vocabulary, template settings, policy/authorization revision and exact candidate
and fallback requests. The D3 reference uses a small opaque value to represent
that exact immutable binding; it does not validate payloads or authenticate it.
D4/D5 must use owned immutable content or trusted nonreusable references with
exact equality verification; a digest alone is not proof. All changes to bound
configuration invalidate the old plan. Prepare is pure; multiple speculative
prepares may exist externally, but no external plan may dispatch itself.

Before any send, reserve exactly one plan against the current session state
under exclusive ownership. Reservation consumes a monotonically increasing
attempt ID, even if canceled or failed. Recompute/verify the plan and all bound
metadata before reservation, reject stale or cross-session plans, and require
all D2/D5 semantic and computational gates for a projected request. No cache
authority means no live projection. The original/full alternative is a new
exact plan, not a silent replacement of a reserved candidate. D3's abstract
`projected` transition means externally qualified, not currently enabled.

## 3. State transitions

| State | Event | Next state / effect |
|---|---|---|
| ready | admit source | ready, advance h only |
| ready | prepare | ready, no mutation |
| ready | reserve verified plan | reserved, consume attempt |
| reserved | cancel before send | ready, H/V unchanged |
| reserved | begin send | sending, exact reserved plan only |
| sending | trusted accepted receipt | ready, set f=h, advance v, record disposition |
| sending | trusted definitely-not-sent receipt | ready, H/V unchanged |
| sending | uncertain result | uncertain, retain pending plan |
| uncertain | conclusive matching receipt | same receipt rules as sending |
| any | invalidation | blocked, consume attempt generation (saturate at max), preserve H |
| uncertain or blocked | trusted fenced complete rebuild | ready, set f=h, advance v and attempt |

All other operations reject without mutation. Repeated uncertainty is idempotent.
Every invalidation consumes a generation, even when already blocked, to revoke
previous rebuild evidence. At counter exhaustion the session stays irrecoverably
blocked. No counter wraps. An accepted receipt binds the actual plan, request identity,
accepted outcome and observed resulting model-facing projection; neither a local
HTTP write nor a transport timeout constitutes acceptance or non-delivery.
A definitely-not-sent receipt must establish that no future late delivery can
occur. Acknowledgement is local state commit, not a promise of exactly-once
remote execution. Duplicate matching last terminal receipt is a no-op when
ready; only the latest receipt is retained, and it is cleared at a new reservation
or recovery. Older receipts, altered receipts and receipts for unsent or foreign
plans reject. Cancel is legal only before begin; no cancel-and-retry on timeout.
Do not auto-retry ambiguous inference or external side effects.

Invalidation includes witness loss, authorization revocation, adapter/template
change, recall requiring omitted occurrences, unexpected transcript mutation or
session ownership loss. Retain the last known V only as diagnostic state, never
as authority to project while blocked. Invalidation while sending prevents an
ordinary late receipt from re-enabling projection. Recovery requires an externally
trusted fence/quiescence proof covering all older attempts and a confirmed full
rebuild of the exact current H, without omissions, under current configuration.
A new isolated engine session can supply the fence only if it cannot receive
old operations or share their mutable state. Rebuild is an exclusive host-controlled recovery operation, not an unrestricted
retry. Its externally unique recovery operation identity and observed full
transcript must be bound into the evidence. If its outcome is unknown stay
blocked; any later recovery must first fence that recovery operation too. The
reference models the completed trusted recovery event, not its transport.
If full restoration cannot fit, reject explicitly. Recovery advances attempt
and v so old plans/receipts cannot be reused. Source admission is blocked while
reserved, sending, uncertain or blocked; upstream must retain/backpressure
incoming data rather than silently discard it. This conservative initial rule
avoids admission/dispatch races; throughput consequences need measurement.

## 4. Proposed hard limits for D4

These are engineering limits, not empirical latency or RSS guarantees. Smaller
host-configured limits may be used, never larger. Validate lengths/counts before
copying, checked arithmetic, all-or-nothing allocation/state publication.

| Resource | Hard maximum |
|---|---:|
| Concurrent sessions per host pool (host enforced) | 16 |
| Source deliveries per session | 4,096 |
| Fields per session | 16,384 |
| Fields per admitted batch | 256 |
| Total owned source bytes per session, including identity/metadata | 16 MiB |
| One payload or protected field | 4 MiB |
| One identity component (origin, domain, scope, schema, object, version, lifetime ID) | 256 bytes |
| All identity and authorization metadata per field | 4 KiB |
| Direct witness mappings per session | 16,384 |
| Retained plan / last receipt per session | 1 / 1 |
| Full or candidate rendered request bytes (each) | 16 MiB |
| Full or candidate token count (each, also bounded by engine context) | 1,048,576 |
| Exact comparison bytes per planning attempt | 64 MiB |
| Source/projection revision and attempt ID | uint64, checked, no wrap |
| Automatic retries | 0 |

Index entries, references and temporary storage must also have explicit bounded
counts. Prefer references into immutable H for V/witnesses, not copied payloads.
Plan and receipt storage must be bounded by the same request/evidence limits;
D4 must account for metadata/container overhead and allocation failure. The host
pool must account for aggregate live allocations, including in-flight render
buffers and source admissions. Limits do not permit silent truncation. If a
counter is exhausted, stop admitting/reserving as appropriate; never wrap or
reuse a lifetime ID. Invalidation must still be possible at exhaustion, but
recovery may require retirement and a new lifetime. Reserve must leave enough
revision capacity for accepted commit. No automatic eviction or TTL semantics.

## 5. Executable protocol reference and exit gate

`research/projection_lifecycle.py` is an immutable Python model of the transitions
above. `research/test_projection_lifecycle.py` checks stale/foreign plans,
read-only preparation, pending exclusivity, source accounting, accepted and
non-delivered receipts, idempotence, ambiguity, invalidation and fenced recovery,
counter exhaustion and a finite reachable-state exploration. The small model
uses abstract source batches, exact plan identity and trusted events; it does not
model actual bytes, witness lookup, authentication, network, cache, persistence,
rendering or allocations. Bounded exploration is not a proof of all concurrent
or failure behaviors. Run `py -3.13 -B research/test_projection_lifecycle.py`.

D4 must implement a separate disabled-by-default typed C++20 path, preserve the
existing compiler, and compare its transition traces against this reference.
Before any live use, D5 must independently verify adapter equivalence, visible
witness identity, full source coverage, actual rendered token prefixes and atomic
engine dispatch authority. D6/D7 must compare to simple authorized ingestion
deduplication and measure actual trajectory costs, including recovery. This
contract adds no automatic semantic authority and establishes no speedup.
