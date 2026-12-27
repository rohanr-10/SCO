# D6b-b1: expanded projection development workload (0.9.7)

## Evidence and decision

The operator's v0.9.6 Windows report showed 208/208 CTest tests and 72/72
completed generation requests. Full vs gated: 3984 vs 3258 submitted tokens;
1445 vs 1083 server-reported processed tokens; 54.159504 vs 39.228901 s
prefill; 58.3828473 vs 44.0207823 s aggregate completion wall time. These
exclude planner and rendering overhead. Strict correct answers were 18/24
vs 17/24. In the subsequent operator-supplied paired answer audit, the six
common errors were `SQLite.` instead of `SQLite`; the additional gated error
was `The Atlas database is SQLite.` instead of `SQLite` at repeat checkpoint 3.
The value was correct but the requested output format was not preserved.
Retrospective factual review is not a replacement for the strict score.
All six restoration branches cost more processed tokens than full history.
The earlier gated and authorized dedup trajectories were identical.
Operator-reported raw inference file SHA-256:
`a5a23d7abbf86e9abd844ca7f1a946fac9df4128eb1537d0b80516626841397f`.
The raw inference artifact is not bundled or independently re-read here.

Decision: keep production forwarding disabled. Expand the structural
workload before running another measured inference campaign. Do not infer
novelty, speedup over simple dedup, or preservation of format compliance.

## Registered workload

Nine six-checkpoint authored development episodes (54 checkpoints):
stable, evolution, scope, authority, envelope, history, unique, long,
instructions. The registry in `run_projection_expanded.py` includes exact
host metadata, payloads, protected questions and teacher-forced answers.
Registry SHA-256 of canonical JSON:
`5e0b2606514f0f2ca5faf0c786ac50b28aaee450289bc99266c52b0ffd428509`.

- Stable and long: authorized repeat deliveries, with long containing
  additional distinct facts rather than repeating the same sentence.
- Evolution: distinct immutable version with changed database/region/channel;
  test later and earlier value queries. No semantic merging of versions.
- Scope: equal text under distinct host scopes; identity isolation test, not
  a scoped natural-language understanding benchmark (scope is host metadata).
- Authority: unauthorized deliveries and independent authorization bindings.
  This is NOT live revocation; earlier grants remain active.
- Envelope: a valid snapshot whose envelope is not omission-safe.
- History: identical occurrence-sensitive event records remain protected;
  questions require counting deliveries.
- Unique: identical bytes but distinct versions, all retained.
- Instructions: repeated human preferences and a changed preference are
  protected; current and historical queries are registered.

## Implementation and bounded experiment

The separate `sco_projection_expanded` test executable receives a bounded
ASCII registry prefix (at most six rows, seven tab-separated fields, each
payload/question/answer <=512 bytes, identity fields <=64 bytes), optional
three token arrays (<=7168 tokens each), and a path of prior simulated
retain/project decisions. It invokes the existing native session and gate.
No core logic or prior historical runner/executable source is changed.
The Python reference independently computes the manifests and witness edges
using exact typed keys and retained-first witnesses; 567 possible decision
prefixes are enumerated across the nine episodes. Fixture metadata are host
assertions, not proof of immutability, truth or current authorization.

Actual capture uses the pinned Llama 3.1 model, engine revision and date;
verify exact renderer bytes and tokenization twice for each manifest, check
committed prior token identity and independent native evidence agreement.
Compare full, always-authorized exact ingestion dedup and native gated
projection on their own histories. Compute prompt counts, hypothetical
prior-only work, independent arm bounds, and exact local shared-suffix
work-difference intervals (candidate minus original) using D6b-a's model.
Report aggregate and per-episode counts, candidate decisions and dedup/gated
manifest disagreement. No generation calls, no actual cache residency and
no dispatch authority. Model/engine/source registration is operator bound;
server identity checks are not atomic slot/cache attestation.

The mock transport uses ASCII byte IDs, not real model tokens. Tests cover
negative controls, path enumeration, identity collision, malformed bounded
input, simulated token prefix loss and deterministic renderer/token drift.
The mock's strict-suffix savings must not be used as a real model result.

## Next gate

D6b-b2 measured development comparison should preserve the original strict
case-folded trimmed exact answer scoring and reject length stops. Register
any secondary factual-equivalence rubric before viewing new generations;
report format errors separately without erasing them. Measure optimizer,
rendering/tokenization and inference overhead on comparable paths. Include
simple dedup as the primary competitor; collapse only genuinely identical
prompt paths for inference, not host overhead. Compare historical compiler
in a separately registered common-capability workload: its replacement and
whole-message omission contract differs from immutable snapshot ingestion.
Do not give one algorithm extra trusted annotations without reporting them.
Independent held-out evaluation and live dispatch authority remain open.
No universal semantic preservation, end-to-end latency benefit, or advantage
beyond simple dedup is established by D6b-b1.
