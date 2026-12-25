# Phase 8.4.4d D4a — typed ingestion candidate planner (0.9.0)

Status: experimental native structural planner only. D4 is split into D4a
(candidate generation) and D4b (owned lifecycle, immutable binding and reference
trace equivalence). D5 must qualify adapter and token/dispatch verification.
This increment is not a live optimizer and does not modify historical grants,
plain-text validation, inference, cache policy, or the D3 reference model.
Baseline: `3c6248992875433dec04494cb4c6a47905c2085d`.

## Restricted interface

`include/sco/projection.hpp` introduces a pure, borrowed typed interface. The
initial implementation handles one logical field per source delivery; it does
not support several independently suppressible fields sharing a source ID.
`ProjectionRequest::source` is the entire ordered, immutable source sequence
for one lifetime, not just the incoming batch. IDs are nonzero and strictly
increasing, not necessarily contiguous. All fields carry the same host-owned
lifetime ID. Actual session ownership, authentication and source durability
remain external. Do not pass ordinary conversation text to this API as if it
were an immutable application snapshot. The only eligible roles in this
increment are user/developer envelopes containing trusted application-owned
inert fields; the host must attest that no instruction, new event, occurrence,
time, freshness, emphasis, or count is being suppressed. Tool, assistant and
system fields can only be protected fields. The API does not parse or render
these bytes, classify natural language, validate protocol envelopes or verify
that an authorization is genuine. Authorization is an opaque exact binding,
not a password or cryptographic credential. The adapter must establish that
all semantically relevant metadata is supplied and that the field can be
omitted while preserving the rest of the original request.

All strings are opaque byte sequences, not delimiter-concatenated keys; no
hash collision is accepted as equality. Snapshot identity consists of the
lifetime and six exact components (origin, domain, scope, schema, object,
version). Role, payload and metadata are exact value attributes. A mismatch
in any of those attributes under the same identity is an identity conflict:
reject the entire plan, including when disabled. A new version with equal
bytes is distinct. A different authorization cannot witness a repeat.
The host must update active authorization information and invalidate plans
on revocation; historical immutable source bytes are not rewritten.

## Candidate algorithm and invariants

`committed_prefix` contains the disposition of every already accounted
source field, in original source order. It must describe the actual model-facing
projection, as asserted by the host. The planner can check its structural
consistency, but cannot attest actual transcript visibility. A zero witness
means retain; nonzero witness means omit that field, with the ID of a directly
retained earlier field. No omission chains. For each snapshot, inspect all
previous snapshots of its identity, including unauthorized and omitted ones,
for conflicts. A new field may be suppressed only if both fields carry active
repeat authorization and omission-safe flags, their authorization bytes match,
and the earlier field is retained in the candidate. Choose the earliest such
witness deterministically. Revalidate every previously omitted field against
its specific retained witness; do not rewrite old choices. All protected fields
remain retained. Any rejection has an empty disposition vector and zero counters.
No partial output or mutation of inputs is permitted.

Induction on field order establishes the structural state-only invariant:
initially no fields are omitted; each new omission has an earlier retained
byte-exact witness of the same identity and authorization; appending a retained
field cannot invalidate prior coverage. The separate all-history conflict scan
rejects inconsistent identity values. This is conditional on the host supplying
complete history and current authorization; it is not semantic equivalence for
arbitrary queries or a proof of model answer quality.

Disabled mode (default) creates no new omissions, but still validates and
preserves the supplied committed prefix. Disabling new projection is NOT full
restoration. A caller that loses witness visibility or authorization must
invalidate the session and use D3 recovery rather than fabricate a new prefix.
No result of this function is permission to send a request. It has no effect
on model state, source state, or dispatch state. The host must retain full source
and original request, and fail explicitly if full restoration is unavailable.

## Bounds

The hard source delivery limit is 4096 (one field each). Limits may be reduced.
Each payload <= 4 MiB, identity component <= 256 bytes, combined lifetime,
identity, authorization and metadata bytes <= 4096 per field. Total variable
source bytes <= 16 MiB. Input strings are borrowed; their storage, numeric
fields, vector overhead and aggregate host-pool allocation are not included
in the variable-byte total. The output has at most 4096 dispositions and one
vector allocation (capacity may depend on implementation). Length and count
checks precede that allocation. A full quadratic scan is bounded by field count
and a maximum 64 MiB comparison-unit budget: one unit per examined earlier
field and one plus the maximum operand length per attempted string equality,
including lifetime equality. This pessimistically charges even early mismatch.
Budget exhaustion fails closed. There is no unbounded retry or network call.
Complexity is O(n^2 + charged bytes), not a claim of a measured latency bound.
Allocation exceptions return rejection with no partial output.

D4b must add owned source admission, batch boundaries, exact immutable plans,
reservation/receipt/invalidation/recovery state and D3 trace comparison. D5
must verify independent adapter output, actual tokens, protected bytes and
engine authority. The present kernel does not enforce session-pool, batch,
rendered request, context-window or retry limits because it performs none of
those operations. It does not prove source immutability across calls; that is a
D4b ownership requirement.

## Qualification

Ten focused native test cases cover defaults, three-checkpoint ingestion,
identity scope/version/authorization separation, collisions, protected fields,
visibility and witness revocation, malformed input, bounds, finite oracle
comparison and allocation failure. The oracle enumerates five-field histories
from a five-symbol alphabet and valid prefix retention masks; it is independent
of production identity comparison but does not exhaust arbitrary bytes or all
invalid mappings. Fault injection covers ordinary allocator failure at the
planner's vector reserve. The installed CMake consumer exercises the new API.
Package version advances to 0.9.0 for the new experimental API. No new model
requests, benchmark speedup or live cache qualification are claimed.

Next: D4b; retain all D1 artifacts, and compare future inference experiments to
simple authorized ingestion deduplication. The current kernel is precisely a
bounded, authorized exact-repeat suppression mechanism, not yet a demonstrated
advantage over that baseline.
