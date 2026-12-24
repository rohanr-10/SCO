# Phase 7.0 — Candidate verification and forwarding gate

## Scope and default behavior

Phase 6.2 passed its managed-flow software tests. The open general-language
semantic problem remains: grammar v1 and v2 have known contextual false
positives, and host-confirmed extraction is not autonomous understanding.
We can implement the forwarding boundary without enabling unrestricted
optimization. `verify_candidate` is an additive, opt-in integration API.
It does not grant omission rights or infer semantics from lexical matches.

## Contract

The host retains the exact full original request (including all metadata).
It must supply immutable `MessageView` inputs only for losslessly represented
plain-text requests and bind the request and candidate to the exact History
instance, revision, model, and current task. The gate checks source IDs,
roles, bytes, order, and plain-text kind against the immutable History. It
cannot inspect metadata not represented by MessageView; unsupported requests
must bypass optimization entirely. Revision is not globally unique.

When explicitly enabled, the gate:

1. Compares original message views to the History.
2. Recompiles using the trusted request, exact revision and limits; no
   caller-produced result establishes authorization.
3. Compares the entire candidate including status, errors, counts, messages,
   and omission evidence with recomputation. Independently checks the
   chronological, disjoint source partition, retained bytes and roles,
   and later retained user witnesses. Recompilation is not an independent
   proof of all compiler logic; a common-mode compiler bug is possible.
4. Rejects unchanged candidates and absent assessors.
5. Calls the synchronous trusted adapter with the exact original and
   recomputed candidate. The adapter must check current task/policy approval,
   actual chat-template validity, actual token counts with identical model
   and generation settings, and cache policy. Both counts must be nonzero
   and the candidate strictly smaller in tokens. A byte reduction alone
   never authorizes forwarding.
6. Returns an owned candidate and provenance only on approval. Every other
   outcome is `use_original` with empty output vectors; the host forwards its
   untouched original request, not the empty vectors. Callback exceptions
   yield fallback. No History mutation or partial output occurs.

The assessor is part of the trusted computing base. No structural check
can guarantee its semantic judgments, completeness of dependencies,
correct token counts, or cache policy. Host authorization must not be
fabricated from untrusted text or unconfirmed extraction. The callback may
not mutate the source, request, candidate, or their backing objects or retain
borrowed spans. Caller must synchronize against mutation and ensure the
approved candidate is used only with the assessed request/model/settings.
Concurrent independent assessments require thread-safe host state.

## Resources and qualification

Structural work is linear in message/evidence count plus binary witness
lookups and byte comparison, in addition to one bounded compiler replay.
The replay may allocate one additional bounded message copy and resolution
metadata; this adds overhead to be measured in Phase 8. The adapter's
runtime and memory must be bounded by its host, not by the C++ function
pointer API. No networking, tokenizer, or model dependency is introduced.
The test assessor returns fixture counts and decisions, NOT real inference
measurements. No real cache reuse or latency benefit is claimed.

18 registered test cases cover opt-in approval, exact source binding,
stale revisions, dependency and protection checks, 13 candidate tamper
variants, disabled and missing assessors, unchanged context, exceptions,
policy/template/cache failures, invalid token counts, absent savings,
invalid limits, ownership and concurrent calls. All 122 prior tests are
retained. The independent installed consumer exercises the new API.

Remaining Phase 7 work: allocation fault injection, fuzzing, adversarial
host-boundary and dependency completeness review, actual engine-template
and tokenizer checks, and independent semantic and task-quality evidence.
Phase 6 general-chat extraction remains open. Do not enable arbitrary
conversation optimization or claim production readiness from these tests.
