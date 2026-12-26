# D5a — independent typed projection evidence gate (0.9.2)

Experimental shadow-only increment. D4b baseline tree
`e268921ec1200aaf45ba34dbf0fe7e781a9498ab`. Operator reports 196/196
MSVC tests, 13,022 retain-all reference transitions with zero mismatches,
11 allocation failure positions, 14/14 D3 tests, and installed consumer.
No live dispatch, adapter authority, persistence, or inference speed claim.

## Contract

`assess_projection_evidence` is read-only, disabled by default, requires
an enabled ready session, and replays both the projected and retain-new
plans on its owned source. The local retain-new alternative preserves old
omissions; it is **not** the full-history counterfactual. An independent
ordered partition check compares all fields in the adapter input manifests
against the exact owned data, including roles, payload, metadata, identity,
authorization bytes and envelope flags. Earlier dispositions must remain
unchanged. Every omitted delivery must have a direct earlier retained
byte-exact witness in the candidate manifest. All omitted deliveries,
including historical ones, require a source-ordered active witness assertion
with exact identity of the edge and authorization contract. Extra or missing
assertions reject. A changed contract requires invalidation/recovery, not
silent replacement of historical authorization. No new omission is a no-op.

The host must supply a truthful fresh authorization view, pin the complete
adapter/model/template/tokenization configuration and authorization epoch
in the common bounded binding, and provide the actual adapter input
manifests and their corresponding token arrays. The binding is an opaque
exact string, not a digest or authentication. This gate cannot establish
that the host supplied current evidence, that the rendered text faithfully
represents these manifests, or that resident tokens correspond to actual KV
state. The gate is deliberately separate from the local reserve API; it does
not authorize live use of that API and cannot prevent an untrusted host from
bypassing it. All evidence is immutable for the call and all session access
is externally serialized. No borrowed views are retained by the result.

The existing cache-work proxy validates the supplied arrays and modeled
cache mode. Require strict token reduction, positive new-token savings at
least the configured margin, and candidate reuse >= original reuse. Unknown
cache state, invalid arrays, or prefix regression reject. A positive result
means conditional one-step savings under the provided cache assumptions;
it is not proof of trajectory benefit or lower latency. In particular, a
shorter candidate can still lose reusable prefix even when immediate new
work decreases: reject that case here. No state mutation or inference.

## Bounds and verification

Input manifest and witness counts are capped by owned source count (4096
hard maximum). Exact field comparisons read at most owned field lengths;
replays use the planner's configured comparison cap individually. Witness
lookups use binary search on the already verified ordered disposition array.
Exact witness byte comparisons can revisit a long retained value, but each
omitted source has the same bounded payload size and contributes to the
session source-byte cap. Token scans are bounded by CacheWorkLimits. Two
replays can allocate bounded vectors; allocation failure rejects. No claim
of a process-wide RSS or timing bound. Replays share planner logic, so tests
also exercise independent manifest and witness checks; no claim of general
semantic equivalence.

## D5b exit prerequisites

Implement a narrow real adapter with explicit data envelopes, lossless
mapping of protected fields, actual rendering and tokenization, pinned
configuration, and reproducible fixtures. Do not treat the host-reported
manifests as proof that actual template output is correct. Establish a real
cache owner with atomic check/dispatch before live authorization; until then
use only shadow estimates or isolated controlled experiments with no claim
of live authority. A trusted receipt and recovery policy remain required.
D6/D7 compare entire trajectories including restore costs and an exact
idempotent-ingestion baseline. No upstream changes at D5a.
