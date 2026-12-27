# SCO — Semantic Context Optimizer

**Deterministic, evidence-constrained context preparation for language-model pipelines.**

`C++20` · `CMake 3.20+` · `v0.9.8` · **Experimental research — not production-qualified**

SCO is an independent native library that explores how to reduce redundant
context before an LLM request is rendered and tokenized, while retaining the
original source history and checking host-authorized omission candidates.
It runs without a model or network dependency in the native core.

[Architecture](#architecture) · [Benchmarks](#development-benchmarks) ·
[Quick start](#quick-start) · [API](#api-overview) ·
[Research report](docs/research-closure-v0.9.8.md) · [Release notes](RELEASE_NOTES.md)

> **Research status:** On the registered development workload, SCO reduced
> submitted tokens by **21.04%** and measured processed tokens by **28.31%**
> relative to full context. Authorized exact deduplication achieved the same
> inference paths with less preparation overhead. Distinct optimizer superiority
> and production llama.cpp integration are not qualified.

## Architecture

SCO sits at the application-side context preparation boundary; it does not
modify model weights, tokenization, attention or the KV cache. The application
owns authority, rendering, the original request and final dispatch.

```mermaid
flowchart TD
    A[Host request and original source history] --> B[Bounded validation and source evidence]
    B --> C{Supported and authorized?}
    C -->|Yes| D[Candidate construction]
    D --> E[Independent verification and conditional cache checks]
    E -->|Accepted under asserted evidence| F[Host selects candidate]
    C -->|No| G[Retain original or fail safely]
    E -->|Rejected or uncertain| G
    F --> H[Host template and tokenizer]
    G -->|Original valid| H
    H --> I[Host-controlled inference]
```

Two separate experimental paths are available: a historical whole-message
compiler and an incoming immutable-snapshot projection planner/session.
They use different omission contracts and have not been combined. The host
must supply trusted semantic declarations, authorization and engine evidence;
SCO does not establish unrestricted semantic equivalence or live cache authority.
Rejected or partial output must never be sent as a successful request.

### Design properties

| Property | Implemented scope |
| --- | --- |
| Source preservation | Owned bounded history, source IDs, spans and provenance |
| Structural evidence | Exact repetition, explicit scopes and replacement links |
| Candidate construction | Host grants, protected sources, dependencies and witnesses |
| Verification | Candidate replay, fail-closed checks and conditional token-work policy |
| Projection lifecycle | Owned admission, local receipts, invalidation and abstract recovery |
| Native packaging | Static `SCO::core` CMake target; no third-party runtime library required |

## Development benchmarks

**Recorded campaign:** 9 authored episodes × 6 checkpoints; 108 actual
completion requests using a pinned Llama 3.1 8B model and single-slot CPU
llama.cpp server. Results below are operator-reported development evidence,
not independently replicated or held-out qualification. Full context and
optimized paths represent 54 checkpoints each; identical dedup/gated paths
share inference requests rather than independent measurements.

### Token efficiency

![Grouped horizontal bars: full, authorized dedup and SCO submitted and processed tokens.](docs/figures/token-comparison.svg)

### Timing and preparation overhead

![Separate-phase preparation and completion times for full context, authorized dedup and SCO.](docs/figures/timing-comparison.svg)

The combined phase sum is **19.54% lower than full context** for SCO, but
**5.90% higher than authorized deduplication**. Preparation includes diagnostic
subprocess launches and HTTP/rendering work; it is not intrinsic C++ cost.
The separate-phase sum is not a direct end-to-end online latency measurement.

### Answer preservation

![Strict and period-tolerant answer counts for the three approaches, out of 54.](docs/figures/answer-comparison.svg)

The sole new strict and period-tolerant discrepancy was `SQLite` versus
`The Atlas database is SQLite.`: the value is correct but the requested
short-answer format was not followed. Original scores are retained; this
retrospective review is not a general semantic accuracy metric.

| Metric | Full context | Authorized dedup | SCO gated |
| --- | ---: | ---: | ---: |
| Submitted tokens | 10,808 | 8,534 | 8,534 |
| Measured processed tokens | 2,815 | 2,018 | 2,018 |
| Prefill time (s) | 103.16 | 74.52 | 74.52 |
| Completion wall time (s) | 112.30 | 84.01 | 84.01 |
| Separate preparation (s) | 7.10 | 6.70 | 12.06 |
| Separate phase sum (s) | 119.40 | 90.71 | 96.06 |
| Strict answers | 47/54 | 46/54 | 46/54 |
| Period-tolerant answers | 54/54 | 53/54 | 53/54 |

**Verification result:** 22/22 constructed cache-regression counterexamples
were rejected by the native gate under asserted resident sequences. These
are hypothetical cache states, not observed live cache authority. All 210
Windows CTest cases and 7 focused protocol tests passed, and the installed
consumer executed successfully. There were zero measured cache-bound violations.

See the [complete research report](docs/research-closure-v0.9.8.md),
[protocol](docs/phase8-projection-final.md) and
[reproduction guide](docs/reproduce-v0.9.8.md) for identities, methodology,
raw-artifact requirements and limitations.

## Quick start

Requirements: a C++20 compiler and CMake 3.20+. Python 3.11+ is needed only
for optional benchmark tooling. Use separate build directories across ABIs.

### Windows — Visual Studio 2022 Build Tools

```powershell
cmake -S . -B build-msvc -G "Visual Studio 17 2022" -A x64
cmake --build build-msvc --config Release
ctest --test-dir build-msvc -C Release --output-on-failure
cmake --install build-msvc --config Release --prefix "$PWD/out/msvc"
```

### Linux — GCC or Clang with Ninja

```bash
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
ctest --test-dir build-release --output-on-failure
cmake --install build-release --prefix "$PWD/out/release"
```

Stop on any failed command. The native-only default build does not register
all benchmark protocol tests. Enable `-DSCO_BUILD_BENCHMARKS=ON` for the full
registered development suite. The optional llama.cpp experiments require a
separate local server and compatible model; neither is distributed here.

### Use SCO in a CMake project

Set `CMAKE_PREFIX_PATH` to the installation prefix and use a matching compiler,
ABI and configuration:

```cmake
find_package(SCO 0.9.8 EXACT CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE SCO::core)
```

A minimal, lossless plain-text validation example (not automatic optimization):

```cpp
#include <sco/context.hpp>
#include <array>

int main() {
    const std::array messages{
        sco::MessageView{1, sco::Role::user, "Keep this context.",
                         sco::MessageKind::plain_text}
    };
    const auto result = sco::prepare_context(messages);
    if (!result.ok()) return 1;
    return result.messages.size() == 1 &&
           result.messages[0].text == messages[0].text ? 0 : 1;
}
```

See the [installed consumer fixture](tests/consumer/main.cpp) and
[build and reproduce guide](docs/reproduce-v0.9.8.md). Mock assessments in
fixtures are test-only, not valid live authorization.

## API overview

| Module | Contract |
| --- | --- |
| `context.hpp` | [Plain-text validation](docs/phase1-contract.md) |
| `history.hpp` | [Owned history and annotations](docs/phase2-history.md) |
| `redundancy.hpp` | [Exact repetition detection](docs/phase3-repetition.md) |
| `resolution.hpp` | [Explicit scope and replacement resolution](docs/phase4-resolution.md) |
| `compiler.hpp` | [Evidence-constrained historical compiler](docs/phase5-compiler.md) |
| `extraction.hpp` | [Restricted preference recognition](docs/phase6-extraction.md) and [elicitation](docs/phase6-2-elicitation.md) |
| `verification.hpp` | [Candidate verification and fallback](docs/phase7-verification.md) |
| `cache_policy.hpp` | [Conditional isolated-prefix token-work advisor](docs/phase8-cache-policy.md) |
| `projection.hpp` | [Immutable-snapshot planning](docs/phase8-ingestion-planner.md) |
| `projection_session.hpp` | [Local ownership and lifecycle](docs/phase8-projection-session.md) |
| `projection_gate.hpp` | [Typed render/token evidence gate](docs/phase8-projection-gate.md) |

## Repository layout

```text
include/sco/    Public C++ headers
src/            Native library implementation
tests/          Unit, oracle, fault and consumer tests
benchmarks/     Opt-in native fixtures and Python diagnostic runners
research/       Executable lifecycle reference model
docs/           Contracts, protocols, figures and research findings
cmake/          CMake package configuration
```

[Development history](docs/development-history.md) preserves the earlier
milestones and links to their original contracts.

## Research status and limitations

The restricted development research track is closed. The final decision is
`no_go_identical_paths` for distinct empirical optimizer superiority. The
library remains an experimental implementation, not a general-purpose
semantic compressor or a production-qualified llama.cpp extension.
Independent held-out qualification, unrestricted language compression,
production end-to-end timing, durable recovery and authoritative cache
state/atomic dispatch have not been established. No general quality or speed
guarantee is implied. See the [research closure](docs/research-closure-v0.9.8.md).

## Licensing and distribution

SCO is open-source software released under the [MIT License](LICENSE).

Developers are welcome to use, modify, distribute, and integrate
SCO into their own projects in accordance with the license terms.

Research collaborations, technical feedback, and independent
evaluations are welcome.

SCO is independently developed and is not officially affiliated
with or endorsed by llama.cpp or its maintainers.
