# Phase 6 — bounded preference extraction (grammar v1)

## Scope and research decision

This is an additive production-path library module, not a general natural
language interpreter. It provides deterministic, source-anchored extraction
from a deliberately restricted English grammar. It makes no claim of novelty,
semantic equivalence or downstream quality. Controlled natural language is an
established approach: https://attempto.ifi.uzh.ch/site/main.php?text=description%2Fdescription.html.
LLMLingua-2 (https://aclanthology.org/2024.findings-acl.57/) instead learns
extractive compression; it remains a useful external baseline. LongMemEval
(https://arxiv.org/abs/2410.10813) provides extraction, temporal reasoning,
knowledge-update and abstention evaluation tasks. None of those methods or
benchmarks is implemented or reproduced by this module.

## Exact grammar

Whole user message only. ASCII case, punctuation and whitespace must match.
Each field accepts these forms, where `<field>` and `<value>` are literal
choices from the table:

- `My preferred <field> is <value>.`
- `My preferred <field> is now <value>.` (change hint, not a replacement)
- `I prefer <value> as my <field>.` (except indentation, which uses
  `I prefer <value> for indentation.`)

| Field | Accepted values |
| --- | --- |
| programming language | C, C++, C#, Python, Java, JavaScript, TypeScript, Rust, Go, Kotlin, Swift, Ruby, PHP |
| database | PostgreSQL, MySQL, SQLite, MariaDB, SQL Server, MongoDB, Redis |
| build system | CMake, Meson, Bazel, Make, Gradle, Maven |
| editor theme | dark mode, light mode |
| indentation | tabs, 2 spaces, 4 spaces, 8 spaces |

Unknown values, non-user messages, pre-annotated sources, alternate spellings,
conditional/negative/quoted/multisentence text and unmatched language abstain.
Even a syntactic match can be sarcasm, an example, or task-local, so it is
only a proposal. `Use Python.` is a request/constraint ambiguity and deliberately
not a match. The source remains unchanged in every case.

## API and trust boundary

`extract_preferences(history, {revision, after_source}, limits)` is read-only.
Each owned candidate has a proposed `SemanticRecord` covering the entire
source, a typed field, a form, and value byte offsets into the original text.
Offsets do not own the source text; resolving them requires the original
history. The field enum is not a slot identifier. The host must determine
scope, confirm annotations, allocate/validate records, and supply any trusted
slot declarations, dependency pins and omission grants separately. No grants
are generated, even for exact repeated phrases. A change hint never infers a
replacement edge. Two differently worded matching statements may expose the
same value but are NOT made byte-equal in the Phase 4/5 APIs.

IDs are proposed monotonically after the latest record, including manually
provided IDs. Host must keep the history immutable during extraction and bind
results to the exact History instance and revision when approving. IDs may
coincide across different histories or speculative calls. Existing annotation
capacity is enforced by `History::annotate`; extraction success does not
reserve capacity or commit state. The host should discard/recompute after any
mutation. The consumer demonstrates the actual installed-library path.

`after_source` is zero or an existing message ID. Scan is a chronological
suffix, including non-user and unknown messages in counters. A successful
cursor only means that suffix was scanned; the host must retain earlier results
or rescan if necessary. On failure, output candidates and advanced cursor
are discarded; diagnostic counters can be nonzero. No mutation on failure.

## Resource model

Defaults: 4096 messages, 4096 candidates, 16 MiB of scanned text; ceilings
65536 messages/candidates and 64 MiB text. Byte budgets charge every scanned
message, not just recognized text. The existing bounded history limits apply.
Indexing annotated sources costs O(R log R) time and O(R) temporary IDs;
scanning M messages costs O(M log(R+1)) plus fixed grammar matching and
O(min(M, candidate limit)) reserved candidate storage. No regex backtracking,
network, model, GPU, or external dependency. No hard RSS/time guarantee.
Allocation exceptions are converted to failure. Fault injection is not yet
qualified. Concurrent read-only calls require no concurrent history mutation.

## Remaining Phase 6 research gates

Measure coverage/precision on independently labeled natural conversations,
including negation, quotation, temporal context, coreference, mixed scopes,
multilingual input and adversarial content. Assess general extraction approaches
(e.g. structured host events or a small semantic model) versus overhead and
false positives. Grammar recognition alone is insufficient for arbitrary chat.
No automatic forwarding, tokenizer savings, paraphrase compression, task
quality, cache reuse or upstream suitability is established here. Until those
gates pass, the integration must remain opt-in and preserve original context.
