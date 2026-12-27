# SCO v0.9.8 — experimental release candidate

Status: publicly released under the MIT License as v0.9.8, an initial research pre-release.
Version remains 0.9.8; this documentation update does not change executable
behavior or modify the measured source identity recorded in research artifacts.

## Included capabilities

- Bounded C++20 validation and owned source history.
- Source-anchored exact repetition, explicit scope/replacement resolution and
  evidence-constrained candidate construction.
- Restricted preference extraction and host-managed elicitation.
- Independent candidate verification, conditional cache-work assessment,
  immutable-snapshot projection and local receipt/recovery state machine.
- Opt-in development benchmarks, native/reference tests and downstream CMake
  consumer fixture.

## Research results

Final Windows qualification: 210/210 regression tests and 7/7 focused tests;
installed consumer passed. All 108 scheduled inference requests completed.
Against full context, the restricted workload measured 21.04% fewer submitted
and 28.31% fewer processed tokens. Authorized deduplication matched SCO's
inference paths and had lower separate-phase preparation cost. SCO rejected
22 constructed cache-regression cases under asserted cache states. Strict
quality: 47/54 full vs 46/54 gated; the new discrepancy was an answer-format
violation. See [the research closure](docs/research-closure-v0.9.8.md).

## Restrictions

Not production-qualified. No general semantic guarantee, live cache authority,
independent held-out qualification or upstream integration. No public release,
license grant or maintainer approval is implied. Owner must decide licensing,
review contributor/third-party rights and approve distribution before publishing.
Do not publish private logs, machine-specific paths or model binaries. Review
benchmark artifacts before making sanitized evidence public.

See [reproduction](docs/reproduce-v0.9.8.md) for build and benchmark instructions.
