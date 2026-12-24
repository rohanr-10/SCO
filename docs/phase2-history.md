# Phase 2 — Source history and semantic records

This additive C++20 library slice establishes the stateful substrate for
future optimization. The Phase 1 prepare_context API and implementation are
unchanged. Package version is now 0.2.0; exact-version consumers must update
their package requirements. No change is made to llama.cpp.

## State and authority

Each History instance is one conversation with an append-only source ledger
and a record ledger. Source IDs and record IDs are positive and strictly
increasing in their respective ledgers, including across batches. Gaps are
allowed. A record is an explicit caller-supplied label and a nonempty half-open
UTF-8 byte range in one existing source. Endpoints must be code-point boundaries.
Overlapping ranges and repeated labels are allowed: no equivalence or truth
claim follows from them. Recover the exact source bytes with record_text and
source role with find_source. No user/system authority may be inferred from a
record label or assistant text. Role, chronology, whitespace and repeats in
source messages remain unchanged. No natural-language extractor exists yet.

The two batch operations are individually atomic, not a single combined
transaction. A successful nonempty batch increments revision once. Empty
successful batches are no-ops. Failed operations return batch-relative indices
where applicable and preserve committed content, counts and revision. Retrying
an already committed batch is rejected by ID ordering, not idempotently accepted.

## Ownership, resource limits and concurrency

Source strings are owned. Record ranges refer to IDs, not raw pointers, so
vector growth does not invalidate stored provenance. Accessors return borrowed
views or pointers; do not retain them across a mutating call or destruction.
No external mutation of returned const objects is supported. Caller-provided
input views must remain valid during a call. A History is neither copyable nor
movable. Use independent instances for independent conversations. Concurrent
read-only access is allowed; the caller must synchronize all access to an
instance when it may be mutated. There is no internal locking.

Cumulative message count and text-byte budgets reuse Phase 1 defaults and hard
ceilings. Record count defaults to 16,384, with hard ceiling 262,144. Invalid
configuration is exposed by valid_configuration and rejects all operations.
Geometric vector growth bounds requested capacities. These are logical limits,
not exact heap/RSS quotas; staging and vector growth introduce temporary
allocations. No automatic eviction is implemented. On exhaustion the caller
must decide how to proceed without losing source evidence. No disk persistence,
crash recovery, cross-process state, or durable snapshots exist yet.

Append validates cumulative bounds and calls prepare_context on incoming
messages; all allocations occur before the nonthrowing commit. Annotation
validates IDs, kinds and source ranges before staging and reserving. Lookup is
binary search. Append is amortized linear in input count and bytes; annotation
validation is O(batch records * log(source count)); record lookup is
O(log(record count) + log(source count)). Vector reallocation can cost O(total
stored entries). A full downstream pipeline will need independent latency and
memory measurement and host request limits. Allocation failures are handled but
have not been fault-injected in qualification.

## Integration and limitations

The installable SCO::core target exposes the new header. The independent
consumer checks both original preparation and state operations. The existing
unsupported tool/structured-message contract remains; the complete original
host request must still be retained by the future adapter. No compression,
semantic redundancy detection, conflict resolution, durable persistence,
automatic extraction, token counting, model inference or cache optimization
is introduced in this phase. Do not deploy this as a context optimizer yet.

## Qualification recorded for this patch (2026-12-24)

- Phase 1 Windows MSVC 19.44: user-reported 20/20 tests and installed consumer
  passed; warning absent with VcpkgEnabled=false.
- Phase 2 Linux GCC 14.2 Release: 35/35 CTest cases passed.
- Phase 2 Linux Clang 17 Release: 35/35 passed.
- Phase 2 Linux Clang 17 Debug ASan + UBSan: 35/35 passed.
- GCC installed package and independent 0.2.0 consumer: built and ran.
- Phase 2 Windows, allocation fault injection, race detector, real model and
  production workload tests remain unqualified.
