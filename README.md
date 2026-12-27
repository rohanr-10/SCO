# SCO — Semantic Context Optimizer

**v0.9.8 | Experimental C++20 research library | Not production-qualified**

SCO prepares context for language-model applications before template rendering
and tokenization. It preserves source history, constructs evidence-constrained
omission candidates and provides conditional cache-work verification. The host
must supply trusted semantic declarations, authorization and engine evidence;
SCO does not autonomously establish semantic equivalence.

The library has no runtime model or network dependency. Optional Python
benchmark tools communicate with a separate local llama.cpp server. SCO is not
integrated into llama.cpp and does not modify its tokenizer or KV cache.

## Research outcome

On nine authored six-checkpoint episodes with a pinned Llama 3.1 8B model,
SCO reduced submitted prompt tokens by **21.04%** and measured processed tokens
by **28.31%** against full context. Authorized exact deduplication produced
identical inference trajectories. SCO rejected 22 constructed cache-regression
counterexamples, but no live cache authority was established. Strict answer
scores were 47/54 (full) and 46/54 (SCO); the additional error was a correct
value expressed in the wrong format. No general quality or speed guarantee.

**Decision:** close the restricted development research track. No-go for
claims of distinct optimizer superiority and for production integration.
Independent qualification was not performed. See the [research findings](docs/research-closure-v0.9.8.md),
[reproduction guide](docs/reproduce-v0.9.8.md) and [release notes](RELEASE_NOTES.md).

## Architecture and trust boundaries

```text
Host-owned original request and source history
  -> bounded validation and source-anchored evidence
  -> host-authorized candidate construction
  -> independent candidate verification / fallback
  -> host-controlled rendering, tokenization and inference
```

Two experimental paths are available: the historical whole-message compiler
and the incoming immutable-snapshot projection planner/session. Their omission
contracts differ; they are not a combined semantic optimizer. Keep the
untouched original request. On unsupported input, absent authority, invalid
evidence or rejection, do not send a rejected/partial output. The host must
choose the original request or fail safely under its own resource policy.

## Windows build (PowerShell, Visual Studio 2022 Build Tools)

```powershell
cmake -S . -B build-msvc -G "Visual Studio 17 2022" -A x64
cmake --build build-msvc --config Release
ctest --test-dir build-msvc -C Release --output-on-failure
cmake --install build-msvc --config Release --prefix "$PWD/out/msvc"
```

Alternatively, use a fresh build directory for MinGW/Ninja:

```powershell
cmake -S . -B build-mingw -G Ninja -DCMAKE_CXX_COMPILER=C:/mingw64/bin/g++.exe -DCMAKE_BUILD_TYPE=Release
cmake --build build-mingw
ctest --test-dir build-mingw --output-on-failure
```

Do not reuse build directories across toolchains. No runtime network dependencies.
The project currently builds a static library, not an executable service.
An installed downstream project can use `find_package(SCO CONFIG REQUIRED)`
and `target_link_libraries(your_target PRIVATE SCO::core)` with the install
prefix in `CMAKE_PREFIX_PATH`. Use a matching compiler/ABI/configuration.

Licensing for public distribution must be confirmed by the project owner.
No LICENSE has been selected or added; this is an internal release candidate,
not an authorized public distribution. No upstream submission or publication
is made by this package.

## Development history (historical milestones)

The sections below describe capabilities at the time they were introduced.
They are not claims of current production qualification.

### Phase 2: bounded in-memory history

Version 0.2.0 adds `<sco/history.hpp>` to the existing `SCO::core` target.
`History` accumulates validated plain-text source messages and explicitly
supplied, source-anchored semantic records. It preserves original text and
roles and does not infer meaning or optimize context yet. See
`docs/phase2-history.md` for the ownership, limits and failure contracts.

## Phase 3: exact repetition evidence

Version 0.3.0 adds `<sco/redundancy.hpp>` and `detect_repetition`. It groups
source-anchored records with identical bytes, roles and known record kinds
across distinct source messages. It never removes context or asserts semantic
interchangeability. See `docs/phase3-repetition.md` for the bounds and contract.

## Phase 4: explicit scope and update resolution

Version 0.4.0 adds `<sco/resolution.hpp>` and `resolve_slots`. Caller-declared
slots and explicit replacement links yield active record IDs, unresolved
multiple-value evidence and provenance edges. No natural-language inference,
implicit last-write-wins or context removal. See `docs/phase4-resolution.md`.

## Phase 5: evidence-constrained candidate compiler

Version 0.5.0 adds `<sco/compiler.hpp>` and `compile_context`. Explicit,
trusted host grants and recomputed slot evidence can produce a smaller owned
message candidate while retaining source history, protected messages and
known dependencies. No grants means no optimization. Candidates are not
forwardable without downstream validation. See `docs/phase5-compiler.md`.

## Phase 6: bounded preference extraction

Version 0.6.0 adds `<sco/extraction.hpp>` and `extract_preferences`, a
read-only, exact grammar recognizer for source-anchored user preference
candidates. The host retains annotation and omission authority. This is a
restricted natural-language extraction foundation, not a general semantic
parser. See `docs/phase6-extraction.md` for the grammar and open research gates.

### Phase 6.1: opt-in grammar extension and semantic diagnostics

Version 0.6.1 adds `extract_preferences_extended`, a separately selected
recognizer that preserves grammar v1 and adds eight literal preference forms.
The diagnostic suite compares both APIs against authored conversational
scenarios, including known contextual false positives. It does not authorize
any extraction or omission. See `docs/phase6-1-evaluation.md`.

### Phase 6.2 — Managed preference elicitation

`preference_question` and `extract_elicited_preferences` provide a bounded,
opt-in API for host-confirmed preference collection. This accepts supported
short replies only with explicit trusted host events and matching adjacent
source messages. It does not authorize context removal or infer intent from
ordinary conversation. See [the contract](docs/phase6-2-elicitation.md).

## Phase 7.0: opt-in candidate verification and forwarding gate

Version 0.7.0 adds `<sco/verification.hpp>` and `verify_candidate`.
The gate checks the original plain-text sequence, replays the compiler,
validates source coverage and rejects modified candidate evidence. Forwarding
is disabled by default; it requires trusted task, template, cache and token
assessment of the exact sequences. Otherwise the host uses its untouched
original request. See `docs/phase7-verification.md`. This is not an engine
adapter or a proof of unrestricted semantic equivalence.

### Phase 7.1: independent policy checks and fault qualification

Version 0.7.1 strengthens the existing forwarding gate with independent
protected-source, dependency, record-span and exact-repeat checks. A separate
allocation-failure test executable and optional Clang fuzz target exercise
failure paths without instrumenting the installed production library.
See `docs/phase7-1-hardening.md`. General semantic authorization and real
engine measurements remain open.

## Phase 8.0: controlled inference benchmark infrastructure

Enable `SCO_BUILD_BENCHMARKS` for fixed synthetic C++ compiler/verifier cases
and the offline protocol test. `benchmarks/run_llama.py` measures an external
local llama-server using its rendered prompts and actual token arrays.
No engine is bundled, no automatic grants are inferred, and no upstream
source is modified. See `docs/phase8-controlled-benchmark.md` for the protocol,
limitations and reproduction steps.

### Phase 8.2: cache transition diagnostic (0.8.1)

`benchmarks/run_cache.py` separately measures repeated full prompts, repeated
reduced prompts and full-to-reduced transitions on a dedicated single-slot
server. It records measured cache counts and preserves strict answer scoring.
See `docs/phase8-cache-diagnostic.md`. No production cache policy is implied.

### Phase 8.3: isolated-prefix token-work policy

`<sco/cache_policy.hpp>` provides a bounded, opt-in advisor for comparing
newly processed token counts under a trusted no-reuse or isolated-prefix
cache contract. Unknown cache state denies optimization. This is not a
latency guarantee or a forwarding authorization. See
[the policy contract](docs/phase8-cache-policy.md) for assumptions and open gates.

### Phase 8.4.2a — development replay

The opt-in `sco_replay_cases` and `benchmarks/run_replay.py` provide a registered
six-episode, 18-checkpoint teacher-forced cold F/O smoke harness using the real
C++ compiler and forwarding gate. This is not a held-out corpus or production
adapter. See [development replay](docs/phase8-replay-development.md) for the
registration contract, measured overhead and remaining research gates.

### Phase 8.4.4a — sequential cache diagnostic

The opt-in `sco_cache_shadow` and `benchmarks/run_sequential.py` measure warm
F/O replay and conditional cache-work estimates. They do not authorize live
cache-aware forwarding. See [sequential cache diagnostic](docs/phase8-sequential-cache.md).

### Phase 8.4.4c-a — offline trajectory analysis

`benchmarks/run_trajectory.py` reconstructs token arrays from the registered
v0.8.7 experiment without generating responses, reconciles measured accounting,
and evaluates conditional causal schedules and hindsight shortest paths.
See [trajectory cost analysis](docs/phase8-trajectory-cost.md). No live cache
authority or general semantic qualification is implied.

### Phase 8.4.4d — prefix feasibility

`benchmarks/run_prefix.py` exhausts bounded subsets of existing authored grants,
recaptures and verifies historical token arrays, and compares restricted and
expanded trajectory oracles. It never calls completion or authorizes live
forwarding. Supply the explicit historical `--template-date "DD Mon YYYY"`
when recapturing tokens. See [prefix feasibility](docs/phase8-prefix-feasibility.md).

## Phase 8.4.4d D4a: experimental ingestion projection (0.9.0)

`<sco/projection.hpp>` exposes a pure, disabled-by-default structural planner
for host-authorized immutable application snapshots. It preserves existing
committed dispositions and proposes only incoming exact-repeat suppression
with direct retained witnesses. It neither changes the existing compiler nor
authorizes live inference. Read the [D4a contract](docs/phase8-ingestion-planner.md)
for the restricted input, limits and remaining lifecycle/adapter gates.

### Experimental D4b local projection ownership

`<sco/projection_session.hpp>` adds bounded owned admission and local
prepare/reserve/receipt/rebuild transitions (0.9.1). Projection is disabled
by default. The API is a local research state machine, not permission to
send requests or proof of actual model visibility/cache authority. See
[`docs/phase8-projection-session.md`](docs/phase8-projection-session.md).

### Experimental D5a projection evidence gate

`include/sco/projection_gate.hpp` checks exact typed adapter input manifests,
current host-asserted witness edges and conditional token-work/prefix safety.
It is read-only and does not authorize live dispatch. See
[the D5a contract](docs/phase8-projection-gate.md) for the trust boundary.

### Experimental D5b shadow adapter

The opt-in `sco_projection_adapter` fixture executable and
`benchmarks/run_projection_adapter.py` compare exact Llama-3.1 template
output and actual token arrays against the native projection evidence gate.
This is a restricted, authored two-checkpoint experiment, never a live
inference adapter. See [D5b](docs/phase8-projection-adapter.md).

### Experimental D6a multi-turn shadow evaluation

`benchmarks/run_projection_trajectory.py` compares full history, simple
host-authorized ingestion deduplication, and the native gated projection
across six authored four-checkpoint episodes. No generation or cache
attestation. See [D6a](docs/phase8-projection-trajectory.md).

### D6b-a offline restoration audit

`benchmarks/run_projection_restoration.py` replays a registered D6a result
against its original native executable, evaluates exact conditional shared
suffix work bounds and simulates full-source restoration using the new
native trajectory probe. See [the scope and limitations](docs/phase8-projection-restoration.md).
No generation, live cache authority or production integration.

D6b measured development diagnostic (opt-in): see
[projection inference protocol](docs/phase8-projection-inference.md). Uses
frozen historical token trajectories; no live optimization authority.

D6b-b1 expanded development shadow workload (opt-in): nine six-checkpoint
scenarios, independent structural reference and full/dedup/gated comparison.
See [expanded protocol](docs/phase8-projection-expanded.md). No live dispatch.

D6b-b2 bounded final development comparison (opt-in): historical replay,
conditional cache-cost counterexamples, independently timed preparation and
measured generation on the registered expanded workload. See
[final comparative protocol](docs/phase8-projection-final.md). No live
forwarding, general semantic guarantee or claimed superiority over dedup.
