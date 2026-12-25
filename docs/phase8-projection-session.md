# D4b — native owned local projection lifecycle (0.9.1)

Experimental local protocol, not live dispatch authority. Baseline
`07874ee0edf027913d66acf0bd093c1f59c47e0b`. The D4a operator log reports
186/186 Windows regression tests, 23,990 finite planner comparisons, 14/14
D3 reference tests and installed consumer success. This increment adds a
separate `ProjectionSession` API without weakening the existing compiler.

## Ownership and bounded admission

One noncopyable/nonmovable session owns an opaque nonempty host-assigned
lifetime ID and the ordered source fields. The host must never reuse that
lifetime ID and must externally serialize all access, including reads. No
mutex, session pool, persistence, networking or engine coupling is supplied.
The immutable fields copy payload, role, metadata, identity components and
historical authorization bytes; the lifetime is stored once. Admission is a
nonempty batch of at most 256 deliveries; source IDs increase across batches.
The 4096 delivery, 16 MiB variable source-byte and 64 MiB comparison limits
remain; lifetime bytes are charged for every field even though stored once.
Smaller configured limits are supported. Shared internal validation preserves
D4a shape checks without running a semantic conflict scan at admission. A
well-formed conflicting identity is retained as source evidence and denies
projected planning rather than silently disappearing from history. Rejected
admissions must remain in the upstream original request/backpressure path.
Admission validates lengths and cumulative bounds before payload allocation;
new owned fields are staged, capacity reserved, then no-throw moved into H.
Batch boundaries are recorded; h advances once per completed batch. No
partial batches. Borrowed getters are valid only until another mutating call,
even one that rejects, because vector capacity changes need not be rolled
back. Logical state and bytes remain unchanged on allocation rejection.

## Local plan and state machine

`prepare(binding, mode)` is read-only. It covers every unaccounted delivery,
retains committed choices, and returns an owned structural plan with lifetime,
h/f/v, next attempt, mode, complete disposition vector, and exact opaque test
binding (1..4096 bytes). A source revision identifies immutable source bytes
within the nonreused lifetime; there is no cryptographic authentication. Plans
may be speculative; reservation recomputes and compares the entire plan under
external serialization. The host must invalidate on any change to bound
configuration. This is not a D5 render/token/config attestation: a caller can
supply a different binding and prepare a new local plan at the same revision.
The local state owner cannot authenticate binding bytes or validate their
meaning. The host must not use a local success as permission for real IO.

`retain_new` retains every newly admitted field, **not** a full rebuild when
there were previous omissions. With a fully retained prefix it can pass
conflicting source through structurally without invoking the quadratic planner.
With prior omissions it revalidates the prefix through D4a and fails closed if
witness/identity evidence is invalid. `project_new` is disabled by default and
requires explicit experimental enablement. It invokes D4a over the entire
source and prior committed dispositions. The local API has no real inference
entry point; projected reservations represent simulated externally qualified
D3 events only. Semantic truth, actual visibility and cache authority remain
external and unverified. D5 must supply the missing mandatory live gates and
bind exact rendered original/candidate requests, token arrays and authority.

Reservation consumes an attempt ID; cancellation is possible only before
begin. A pending plan is held exactly once. Begin, uncertain, finish and
cancel compare the complete pending plan. Accepted local receipts commit all
source dispositions and advance f and v; definitely-not-sent receipts leave
source backlog unchanged. Exact last receipt retries are no-ops; differing
or older receipts reject. Evidence is a bounded opaque test byte string, not a
network acknowledgement. Finish stages allocations before committing, so an
allocation failure leaves a pending unresolved attempt, not an automatic
retry. Invalidation blocks further publication, advances/saturates generation,
and clears last receipt. Rebuild requires matching lifetime/revisions,
nonempty bounded operation/evidence bytes, and trusted abstract fence/full
confirmation flags. It records all sources as retained and advances f/v and
attempt, never reuses old pending authority. These flags do not prove a fence
or actual transcript. Caller must not fabricate them for live use.

**Conservative deviation from abstract D3:** invalidation or recovery
permanently disables new projections for this session lifetime. This avoids
reusing historical authorization bytes after a possible revocation. Re-enable
requires a new nonreused lifetime with authoritative source reconstruction
and fresh authorization. D5 may design a separately qualified current-auth
view; no silent rewrite of immutable source is permitted. Full local plans
remain possible after recovery. No automatic retries or eviction. Counters
are checked before advance; attempt saturates on invalidation. Native maximum
counter reachability is not exhaustively tested (D3 reference covers small
abstract counter boundary tests).

## Resource and qualification boundary

Internal vectors have bounded element counts, one pending plan and one last
receipt (mutually exclusive); prepare/reserve may temporarily own another
bounded plan and view array, admission stages one batch, and finish/recovery
stage one disposition vector. Variable source-byte bounds exclude container
capacity/allocator overhead; no RSS guarantee. External plan copies, source
requests, engine buffers and aggregate session count are host responsibilities.
No durable storage, real adapter, model/template byte verification, real
receipt authority, thread synchronization or real cache snapshots are added.

Focused native tests exercise ownership and aliasing, disabled default,
local projected lifecycle, ambiguity, stale and tampered plans, conflict,
limits, invalidation/recovery, and ordinary allocation failure. The separate
Python differential trace test drives the native retain-all state machine
against the D3 reference using a fixed seed and explicit paths. It compares
transition acceptance and counters/phase/source frontier, not arbitrary
payloads, true engine behavior or all concurrent histories. Projected paths
are tested separately; permanent disablement after recovery is intentional.
Run `py -3.13 -B research/test_native_projection_lifecycle.py --exe <native-test-exe>`.
Before a live deployment, D5 must implement independent adapter equivalence,
complete request binding, exact rendered token checks, authorization freshness
and atomic cache/dispatch verification. D6/D7 must measure actual inference
and recovery trajectories against simpler ingestion deduplication. No speedup
is established by this increment.
