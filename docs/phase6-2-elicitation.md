# Phase 6.2 — Host-confirmed preference elicitation

## Scope

The Phase 6.1 diagnostic found contextual false positives in both grammars.
An identical sentence can be genuine, quoted, roleplayed, or requested as a
sample. Adding more lexical rules cannot establish speaker intent. Keep both
existing grammar APIs and their diagnostic counts unchanged; do not use their
outputs as automatic authorization to annotate or omit messages.

The new opt-in API `extract_elicited_preferences` supports a managed host flow.
The host presents the canonical question returned by `preference_question`,
receives the answer, and independently confirms that it is a real personal
preference in the intended scope. It submits an ordered event containing both
local source IDs and the field at the current revision. In a UI, explicit
confirmation can supply this evidence. The host MUST NOT manufacture the event
solely because a message looks like a canonical question or answer. The API
is a typed trust boundary, not cryptographic authentication or intent inference.
The host must bind events to the correct conversation and revision; cross-history
IDs and equal revision numbers are not globally unique.

The library requires adjacent assistant/user messages with the exact registered
question, rejects wrong fields, roles, stale revisions, duplicate or unordered
events, unknown answers, prior annotations, and change hints. Short answers
must be exact allowed values with at most one final period. Full statements
must match either existing grammar with the same field and statement form.
It returns owned candidate metadata with original byte offsets; no source
text is modified. Record IDs are assigned after existing records and remain
valid only at the supplied History/revision. No event is discovered implicitly.
An invalid event rejects the entire batch, and no annotation is committed.

`ExtractionLimits.max_messages` counts both messages in each pair;
`max_text_bytes` bounds their total bytes, `max_candidates` bounds events.
Existing annotations are indexed in O(R log R) time and O(R) space, where R
is bounded by the History record limits. Source lookup is O(log M) per event;
text processing is bounded by the two message lengths and fixed grammar.
Concurrent read-only use requires the same external synchronization as History.

## Integration boundary

The question is part of the semantic evidence for a short answer. Keep it
and the answer in source history and preserve them in inference context unless
a future compiler/verifier explicitly understands the dependency and can
qualify a transformation. This API does not grant scope, replacement or
omission rights and must not be wired directly to omission grants. Missing
events yield no candidates. Unsupported input is an error and callers must
retain the original context. The host confirmation itself is outside the
library's verification capability.

This is an incremental production-intended API for a narrow managed flow, not
an autonomous semantic extractor. The five fields and original allowlists
are unchanged. There are no new general-chat accuracy claims. Phase 6 remains
open for independently labeled multi-turn evaluation, general extraction and
scope/intent qualification. The earlier 44-case diagnostic remains a known
limitation. Token reduction, cache effects, task quality and llama.cpp
integration remain unmeasured.

## Tests

Twelve registered cases exercise absent events, all fields, both full-statement
grammars, invalid answers/questions, roles, adjacency, atomic batches,
annotations, limits, stale revisions, record-ID overflow and concurrent reads.
The installed CMake consumer links and exercises the new API. The old 110
cases remain unchanged. These are software contract tests, not independent
semantic-accuracy measurements.
