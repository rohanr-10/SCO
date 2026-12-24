# Phase 5 — Evidence-constrained candidate compiler

Version 0.5.0 extends SCO::core with `compile_context` in
`<sco/compiler.hpp>`. Earlier public APIs are unchanged. The compiler consumes
an immutable History, exact revision, explicit slot declarations, trusted host
omission grants, known source dependencies and optional protected source IDs.
It is a real library path producing owned message candidates, not a model or
an end-to-end integration. The original History is never changed.

## Authorization and interpretation boundary

The host must bind all inputs to the originating History instance. Revision
is not a conversation identity. The host must establish that each grant is
appropriate for the current task, that the source labels and declarations
are trustworthy, and that all known dependencies and protected messages are
supplied. Conversation text cannot grant its own omission. The compiler does
not authenticate the host or infer semantic meaning; metadata alone is not
proof that a message is disposable. With no grants the result is unchanged,
provided the other supplied metadata is valid.

Resolution is recomputed in the call, rather than accepting a potentially
forged or stale result. Each grant must name exactly one older and one newer
whole-message record, with exactly one annotation per source, both user role,
same fact or preference kind and same explicitly declared slot. The witness
must remain active in a slot with no competing distinct active byte values.
Two supported reasons:

* exact_active_repeat: both records are active in that slot, hence their
  complete source texts are byte-identical under the Phase 4 comparison.
* explicit_replacement: the witness directly replaced the older record in
  Phase 4 resolution and is still active. Transitive replacement is not
  sufficient for this version.

Constraints, requests, observations, unknown records, unannotated messages,
partial or overlapping record spans and all non-user roles cannot be omitted.
The last user message and last N messages (default 4, minimum 1) are always
protected. All declared prerequisites are pinned, even if the dependent is
also granted omission. Dependency endpoints must exist and differ; cycles
need no traversal because every prerequisite is pinned. Host-pinned sources
are always protected. Duplicate omission grants and any grant whose witness
would also be omitted reject the entire request. No automatic deduplication.

## Output and failure contract

The output is either unchanged or candidate. Retained messages are byte-for-byte
copies with original role, ID and ordering. Each omission has the old source,
retained witness and original grant; these are returned in chronological
source order. Original/candidate byte counts measure only message text, not
chat-template overhead or tokens. A candidate can change conversational turn
structure; it is not safe to forward automatically. In particular, dropping
an earlier user turn could make a template reject the role sequence or alter
interpretation of an assistant response. A later adapter must check exact
request identity, template validity, actual token count, cache reuse and
registered task-quality/policy requirements; otherwise use the original.
No end-to-end semantic equivalence is claimed. On any error all output vectors
are empty, and the host must retain the original request. Error indices refer
to the offending input span (declarations for resolution_failure, dependencies
for invalid_dependency, pins for invalid_protection, grants for grant errors).
No exception escapes supported allocation failures. The caller must synchronize
against History mutation, and keep request spans immutable during execution.

## Resource model

Default grant count 4096, dependency count 16384; hard ceilings 65536 and
262144 respectively. Protected sources bounded by max_supported_messages.
Resolution budgets are inherited and checked before work. Source and record
indices are binary searched; auxiliary metadata is linear in history and
resolution sizes, plus copies of retained text bounded by the original history
limit. There is no pairwise scan across all grants or graph traversal. The
compiler adds O((R+E+P) log M + (D+G) log R + M) structural work (M messages,
R records, E dependencies, P pins, D declarations, G grants), plus Phase 4
resolution and copying retained bytes. These are logical bounds, not RSS or
wall-clock guarantees. Allocation fault injection and Windows qualification
are separate from Linux unit testing.

## Integration example

See `tests/consumer/main.cpp` for a real downstream CMake consumer. It uses
an explicitly declared preference replacement and checks that the output
candidate omits only the authorized older source. No llama.cpp modification
or tokenizer dependency is introduced in this phase.
