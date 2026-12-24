# Phase 8.0 — Controlled real-engine measurement harness

Status: opt-in experimental qualification infrastructure, not a production
inference adapter. The installed SCO core and previous public APIs are unchanged.
No changes to llama.cpp are required.

## Scope and protocol

The C++ `sco_benchmark_cases` executable calls the existing history,
annotation, slot resolution, compiler and verifier APIs using four fixed,
synthetic, host-authorized cases. No automatic extraction or arbitrary input
is used. The default protected four-message suffix is retained. The historical
query deliberately grants no omissions. The `assess` command reconstructs the
same deterministic case and is only a benchmark bridge for trusted external
counts; never expose it to untrusted callers or use it as a general adapter.
The Python driver verifies that the gate returns exactly the expected messages.

| Case | Source messages | Candidate messages | Expected answer |
| --- | ---: | ---: | --- |
| repeat8 | 9 | 4 | SQLite |
| repeat32 | 33 | 4 | SQLite |
| replacement | 5 | 4 | SQLite |
| historical | 9 | 9 | 8 |

These counts are structural, not token savings. The first three cases test
known safe transformations for their specified tasks; the fourth tests
abstention when chronology/count matters. The fixtures intentionally contain
consecutive user turns. A model template that rejects such sequences is
incompatible with this experiment; do not force a different template to make
it pass. Other model families, longer realistic workloads, tool messages and
independently annotated conversations are outside this stage.

The driver requires Python 3.11+, uses only the standard library, and connects
to `127.0.0.1` via HTTP without proxies, redirects, or external services. Use a
dedicated, trusted, single-slot local llama-server with a single loaded instruct
GGUF and no concurrent traffic. It must implement `/health`, `/apply-template`,
`/tokenize` and `/completion`. See upstream `tools/server/README.md` in the
local checkout. It renders both sequences, checks literal text/count/order,
then tokenizes the rendered strings (`parse_special=true`, `add_special=false`
by default; explicit `--add-special` opt-in for models requiring it). It sends
exact token arrays to native completion; this is **not** an assertion of
byte-identical behavior to the OpenAI-compatible chat route. Template-specific
BOS/EOS behavior and assistant-generation markers must be validated separately.

For the fixed tasks, reduced sequences require positive token savings and
structural gate approval before inference. Candidate template/tokenizer failure
or no savings means baseline only. A failure of the original path or an
inconsistent engine response aborts the campaign. No raw user conversation is
transmitted. The server must be trusted; arbitrary server output is not a proof
of semantic correctness. The runner bounds token count, output length, repeats,
HTTP response bytes and socket inactivity timeout; it does not impose a hard
wall-clock deadline on a malicious streaming peer.

## Build and offline qualification

```
cmake -S . -B build-phase8 -DSCO_BUILD_BENCHMARKS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-phase8 --config Release
ctest --test-dir build-phase8 -C Release --output-on-failure --no-tests=error
```

For multi-config builds, executable paths include `Release`. There are seven
native fixture tests and one Python protocol test (seven unittest cases), in
addition to the existing 149 CTest tests. Python tests use a fake transport,
not a tokenizer or inference engine, and emit no performance evidence.

## Real measurement

Start a dedicated llama-server with a suitable model, a context of at least
8192 tokens, one slot, local-only bind, and no other clients. Record actual
server build revision, model file identity/quantization and the startup
command. Example runner (adjust paths and platform syntax):

```
python benchmarks/run_llama.py --exe build-phase8/sco_benchmark_cases \
  --port 8087 --repeats 3 --model-label MODEL_AND_HASH \
  --engine-revision SERVER_BUILD_REVISION --output out/phase8-run.json
```

Create the output directory first. The driver refuses existing result files.
It records original and candidate token counts; construction/compile and
verification CPU timings; render/tokenize wall times; completion prefill,
generation and wall times; server-reported cache counts if available; exact
answers and quality outcomes. The same seed is paired between variants, and
order alternates. The measured arrays are forwarded unchanged; mismatched
engine counts or truncated output invalidate the run. A stable server alias
is required, but the actual model file/build provenance is operator-recorded.
The report contains only synthetic prompts' answers and local metadata.

`quality_gate_pass` means all three eligible controlled cases were approved,
all baseline/candidate exact-match answers succeeded across repeats, and the
historical case used the original. It does not mean general semantic safety,
real-world statistical noninferiority, or net speedup. Cache reuse is requested
off; physical coldness is not guaranteed. Wall timings exclude fixture
construction, rendering, tokenizer and verification; these are reported
separately and are not a measured end-to-end integrated latency. No TTFT,
active/allocated KV memory, warm-cache comparisons, production workload
coverage or real engine results are provided by the offline tests. Those are
future Phase 8 gates. Phase 9 adapter integration remains pending.
