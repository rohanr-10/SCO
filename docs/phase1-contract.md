# SCO Phase 1 — Context preparation contract

Status: initial implementation; Windows qualification and downstream adapter remain open.

## Scope

SCO is an independent C++20 library, not a model, tokenizer, executable demo,
or a modification of llama.cpp. This initial slice is the input validation and
byte-preserving output stage of the intended context preparation path. No
semantic extraction, deduplication, summarization, or token savings are
implemented. It is not ready to deploy as a context optimizer.

Input comes from a future adapter before chat template rendering. The adapter
must retain the complete original request. It supplies borrowed message views
in original order, with stable positive, strictly increasing source IDs and
explicit roles. Plain-text eligibility must be explicitly declared; the
default message kind is unsupported. No authority is inferred from message text. The caller must
not mutate the input or invalidate any view while prepare_context runs.

Only plain-text system, developer, user and assistant messages are accepted.
Empty messages and empty sequences are preserved, not interpreted as deletions.
Tool messages, multimodal data, tool calls, names, attachments, and any other
structured metadata not represented by the plain-text contract must be marked
structured by the adapter. Never flatten or silently discard those fields.
The API rejects structured/unknown kinds and tool roles. Caller routing for
unsupported input is not implemented yet; a future adapter may pass through
its intact original request under its own request limits and validation.

The output is owned and preserves IDs, roles, order, UTF-8 bytes, whitespace,
repetition and contradictions exactly. It does not claim natural-language
semantic equivalence beyond byte identity. NUL and invalid UTF-8 are rejected.
No normalization, chat templating, tokenization, or inference occurs in SCO.

## Failure and resource contract

Reject with an empty output, zero output bytes, a stable error code, and where
applicable a zero-based offending message index. A rejected result must never
be mistaken for a successful empty conversation. All limits are byte/count
limits, not model-token or process-memory quotas. Defaults: 4096 messages,
4 MiB per message, 16 MiB aggregate text. Hard ceilings: 65536 messages,
8 MiB per message, 64 MiB aggregate text. Limits must be positive and the
per-message limit cannot exceed the aggregate limit. Caller also needs HTTP,
input ownership, concurrency, memory and model context limits at integration.
Validation is O(messages + inspected bytes); copying is O(messages + bytes).
Actual allocator overhead and caller-owned memory are not counted by text_bytes.
Allocation/length failures yield rejection; allocation failure has not been
fault-injected. Inputs are not modified. No persistent state or mutable global
state is used; independent calls can run concurrently with immutable inputs.

## Integration boundary

The exported CMake target is SCO::core, available after installation via
find_package(SCO CONFIG REQUIRED). A future adapter will handle actual chat
request schemas, template rendering, tokenizer counts, and route decisions.
It must use an unchanged baseline for unsupported messages or reject malformed
requests according to the host's own policy; it must never submit partial
output. The actual upstream interface and acceptance are not yet qualified.
Do not modify llama.cpp or submit this foundation as an optimization feature.

## Next gates

Windows compiler/build and CTest qualification; history/provenance contracts;
validated transformation rules; semantic safety and task-quality experiments;
actual tokenizer/template-based evaluation and prefix-cache benchmarks;
end-to-end adapter and maintainer scope feedback. No scientific novelty or
performance result is asserted by this implementation.
