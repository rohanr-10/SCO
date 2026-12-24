# Phase 3 — Exact repetition evidence

This additive library stage establishes a deterministic candidate detector,
not a semantic equivalence oracle or context deletion mechanism. Phase 1 and
Phase 2 public interfaces remain unchanged. Package version 0.3.0 requires
exact-version consumers to update their requirement.

## Contract

For each source-anchored record with a known kind, use the tuple (source role,
record kind, exact referenced UTF-8 bytes) as a grouping key. Report a group
only when at least two distinct source messages share the key. Include every
matching record ID in that group, even multiple annotations of one source.
Groups are ordered by role and kind enum value, then lexicographic byte order;
within a group sort by source ID, then record ID. Unknown record kinds are
excluded. No Unicode normalization, case folding, whitespace folding, hashing,
fuzzy matching or unverified paraphrase merging occurs. Identical substrings
may mean different things; even identical entire messages can differ in scope,
emphasis, or chronological applicability. The detector is intentionally not
permission to omit or replace records. Labels are caller assertions, and roles
are preserved without authority escalation. There is no automatic extractor.

The result owns record IDs, not text or pointers. These IDs are meaningful only
for the same originating History instance and its recorded revision; revision
alone is not a conversation identifier. Caller must bind the result to its
originating history. Do not use stale results for decisions. Source and record
ledgers are never modified. External synchronization remains required against
concurrent mutation; concurrent read-only analysis is supported.

## Work and memory bounds

The detector rejects invalid configurations, invalid history, and history
record counts above the requested analysis limit (including unknown records).
Default limit is 16,384 records; hard limit is 262,144. The default byte
comparison budget is 128 MiB, with a hard limit of 1 GiB. Each same-role,
same-kind text comparison charges the shorter byte length before comparing.
The budget counts conservative comparison work, not actual CPU instructions,
wall time or memory. A fixed bottom-up merge schedule avoids implementation-
dependent sorting comparison counts. Source lookup is binary search. Sorting
uses O(R log R) comparisons, with bounded charged byte work, and grouping is
linear. Additional memory is O(R) entries, scratch entries and output IDs;
no copies of source text are required. These are logical bounds, not exact
RSS limits. Budget exhaustion, invalid input or allocation failure returns no
partial groups. No optimizer output is generated on either success or failure.

## Qualification and open work

Tests cover exact grouping, role and label isolation, same-source records,
chronology, Unicode and byte distinctions, intervening corrections, limits,
atomic budget rejection, deterministic replay, a seeded independent map-based
oracle (250 cases), and concurrent readers. These tests do not establish
natural-language equivalence, compression, downstream task accuracy, cache
benefits, durable state, or production readiness. Scope and conflict analysis,
compilation, automatic extraction, token evaluation and host integration remain
future stages. Allocation fault injection and Windows validation remain open.
