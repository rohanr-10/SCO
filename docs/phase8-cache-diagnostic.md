# Phase 8.2 — Controlled warm-cache diagnostic

This benchmark-only addition preserves the original cold-request runner and
all core algorithms. It uses the same four synthetic, host-authorized cases
and exact scoring. It is not a general production cache policy or realistic
multi-turn conversation benchmark.

Use a dedicated, trusted, single-slot server at the same revision and model
configuration as the cold campaign. No concurrent requests. For each repeat,
measure these ordered pairs, alternating pair order across repeats:

| Pair | First request (cache disabled) | Second request (cache enabled) |
| --- | --- | --- |
| full_to_full | original | original |
| reduced_to_reduced | verified reduced | verified reduced |
| full_to_reduced | original | verified reduced |

The historical case runs only full_to_full. The candidate is never sent
unless the existing C++ fixture gate approves it after actual template and
tokenization checks. This gate's cache approval is a fixture authorization,
not a real deployment policy. Preparation failure aborts the diagnostic.
Both requests use the same generation parameters as Phase 8.0. Actual
server timing counts must partition each prompt into processed and cached
tokens; the prime must report zero reused tokens. Positive reuse on all
same-prompt warm requests is required for `warm_reuse_observed`. Zero reuse
on a full-to-reduced transition is legitimate. A missing or inconsistent
count aborts qualification rather than substituting an estimate. Cache
counts are server-reported, not an independent physical measurement.

Record exact answers, per-request timings, token common-prefix length,
cache counts and pair/second-request median wall latency. Pair latency is
the sum of both measured completion calls, not integrated end-to-end time.
Fixture preparation wall time is reported separately. No claim of benefit
is made from quality or reuse gates alone; compare warm full and reduced
paths, particularly the full-to-reduced transition. Identical prompt repeat
is a narrow diagnostic, not evidence for growing conversations or cache
allocation savings. Future experiments need append/change workloads,
independent realistic tasks, TTFT, resource and net cost measurements.

The pinned upstream server documentation for revision
`571d0d540df04f25298d0e159e520d9fc62ed121` describes `cache_prompt`,
`cache_n`, `prompt_n` and token-array completion in `tools/server/README.md`.
The local server must actually satisfy this protocol. Offline tests simulate
cache behavior and do not establish compatibility or speed.

Build with `SCO_BUILD_BENCHMARKS=ON` and run CTest. For actual inference:

```
python -B benchmarks/run_cache.py --exe build-phase8/sco_benchmark_cases \
  --port 8087 --repeats 3 --model-label MODEL_AND_HASH \
  --engine-revision SERVER_BUILD_REVISION --output out/cache.json
```

Use the multi-config Release path on Windows. Output must not exist. A
complete, exact-answer-passing campaign with positive same-prompt reuse
returns 0. Failure is recorded when possible, with nonzero exit status.
The previous Phase 8.0 reports remain unchanged.
