# Phase 7.1 — Independent checks and failure-path qualification

This additive maintenance release retains the existing public APIs. The
trusted host and immutable input requirements from Phase 7.0 still apply.
Optimization remains disabled by default. No extraction rule grants authority.

## Verification changes

After replaying the compiler and comparing the exact candidate, the verifier
checks independently that the retained sequence is strictly ordered, that
no protected tail or latest user message was omitted, that all explicit
pins and dependency prerequisites survive, and that omission record IDs
bind to the omitted and retained source messages. Both records must span
whole messages and have matching fact/preference kinds. Exact-repeat
witnesses must be byte-identical; unknown omission reasons are rejected.
These checks allocate no additional containers. They do not independently
prove slot replacement semantics, complete dependency discovery, unique
annotations, or semantic equivalence. They supplement rather than replace
compiler replay. Each omitted source is visited once; record and retained
source lookups are logarithmic. Exact-repeat comparisons are bounded by
original omitted text size. The new checks use the existing mismatch fallback.

## Allocation failures

The dedicated test executable replaces ordinary global C++ new/new[] and
delete only in its own process. A thread-local switch fails all subsequent
ordinary allocations after N successes. Each case reconstructs its mutable
fixture before injecting a failure and sweeps until success. Nine CTest
entries cover prepare, append, annotate, repetition, resolution, compiler,
both extraction grammars, elicitation and verification (including a trusted
callback that allocates). Assert empty rejected output, unchanged state and
revision where applicable, retry success for mutations, and fallback before
forwarding. This is not a process-wide memory quota or exhaustive allocator
coverage: aligned/nothrow allocations, OS failures and all possible input
sizes and concurrency interleavings are not injected. The installed library
has no replacement allocator.

## Fuzzing

Optional separate Clang/libFuzzer target (default OFF) instruments a separate
copy of the core with ASan/UBSan and coverage. Arbitrary bytes up to 4096
exercise input validation, UTF-8, role rejection, history and extraction.
A fixed authorized candidate exercises mutation of retained data, role,
witness, revision, dependencies and explicit pins. Assertions ensure that
mutated candidates never reach the assessor. Counts are fixture values.
Fuzzing is bounded evidence, not a proof. No network or model is required.

```sh
cmake -S . -B build-fuzz -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DSCO_BUILD_FUZZER=ON
cmake --build build-fuzz --target sco_context_fuzzer
./build-fuzz/sco_context_fuzzer -seed=12345 -runs=10000 -max_len=4096
```

Normal MSVC builds leave fuzzing OFF. The default CTest suite now has 149
cases, including all 140 prior cases. The package version is 0.7.1; the
installed-consumer test requests that exact version.

Remaining gates: independent semantic/task evaluation, actual model chat
rendering and token measurement, cached and uncached inference timing,
real-world workloads, adapter integration, and upstream scope review.
