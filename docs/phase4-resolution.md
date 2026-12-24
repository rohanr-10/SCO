# Phase 4 — Explicit scoped slot resolution

Version 0.4.0 adds a read-only, model-independent resolution API to SCO::core.
Existing Phase 1–3 APIs remain unchanged. Exact-version CMake consumers must
update their package requirement.

## Contract and interpretation boundary

The host supplies a set of declarations binding existing fact, constraint or
preference record IDs to nonzero (scope_id, key_id) pairs. IDs are opaque and
local to the originating history. Record spans are the declared value bytes.
No scope inheritance, wildcard, implicit role precedence, natural-language
interpretation, or automatic identification of replacement occurs. A source
role cannot be promoted by declaration metadata. Other record kinds and
undeclared records are not resolved. Declarations do not authenticate meaning.

For each (source role, record kind, scope_id, key_id), replay declarations by
source ID then record ID, regardless of annotation or input ordering. An
assertion adds an active record; an explicit replacement names exactly one
previously active record in the same group and a strictly earlier source
message. A valid replacement deactivates only that target and activates the
new record. No implicit last-write-wins, equal-value merging, or transitive
removal of other active assertions. Multiple assertions from one source may
coexist, but same-source replacement is rejected. A second replacement of an
already superseded record fails the entire analysis. The output lists active
records and explicit replacement edges in chronological order within each
slot, sorted by role, kind, scope and key. Multiple distinct active byte
values are flagged, not adjudicated as logical contradictions. Even a single
active value is not proof that the original message can be omitted.

The host must bind declarations/results to the exact History instance and
revision; the API rejects a stale expected revision but revision alone cannot
identify a conversation. Unlisted records and original messages remain
untouched. A result is not a deletion authorization or a complete semantic
state. No persistence, inference, tokenizer or optimizer output is produced.
Caller supplies synchronization against mutation; read-only concurrent calls
are independent. Errors return no partial slots; declaration error indices
refer to input order, not chronological order. Successful results are owned.

## Limits

At most 16,384 declarations by default, hard ceiling 262,144. Source and
record lookup are binary searches; integer-key sorting takes O(D log D)
comparisons and replay O(D log D) including predecessor lookup. Memory is
O(D) entries, indices and results; text is borrowed only within the call.
Each active comparison charges min(value byte lengths) before comparing
against the first active value, stopping once a distinct value is found.
Default comparison budget 128 MiB, hard ceiling 1 GiB. These are logical
work bounds, not exact wall-time or RSS guarantees. Limit and allocation
failures return no partial output. Allocation fault injection is not covered.
