# D6a — multi-turn ingestion projection shadow evaluation (0.9.4)

Baseline `ee99c84389789adb88f15637c56bf7596c062b8d`. D5b operator
reported 205/205 Windows tests, six focused tests and an installed consumer.
The real Llama-3.1 capture had one conditional candidate (121 to 97 prompt
tokens, 79 prior-prefix tokens for both; modeled new work 42 to 18) and
three retain-only controls. No generation or actual cache authority.

## Development experiment

Six authored episodes, four checkpoints each. Every checkpoint adds a
protected system or fixed assistant message, one snapshot or protected data
message, and a protected question. Cases: authorized repeat, mixed withheld
authorization/new version/protected repetition, two successive versions,
unique versions, long authorized repeat (four exact copies inside one field),
and protected repetition. All snapshot values are identical across versions;
version identity, not text equality, governs eligibility. Eight potential
new omissions, sixteen structural no-op steps. No recall or restoration in
this increment. These are synthetic development fixtures, not held-out,
real-world workloads. Fixed assistant answers are teacher-forced, not output
from the model. The `long` case is a constructed stress fixture, not an
estimate of the distribution of application payload sizes.

Compare three independent trajectories, each with its own prior prompt:

* `full`: all original messages, never suppressed.
* `simple_dedup`: independent Python dictionary of exact authorized
  snapshot identities/bytes in the supported fixture registry, retaining
  the earliest visible witness. Always suppress a new eligible repeat.
* `gated`: native planner and independent D5a gate, selecting only a
  conditional candidate under prior-prompt-only cache assumptions.

The full-history counterfactual is NOT the gated path's retain-new
alternative. After an omission, the latter retains earlier committed
omissions. Every selected native plan is replayed as an acknowledged local
simulation at the next checkpoint. The path is supplied by the runner and
is not an engine receipt; native replay does not independently attest past
rendering or cache state. A separate Python registry checks the native
source, prior, retain-new, candidate and direct witness edge lists exactly.
All 90 possible prefixes of the six four-checkpoint decision trees are
compared in the finite manifest test. No historic source data is discarded.

## Rendering and measurement

Use the already qualified restricted Llama-3.1 exact template envelope,
optional fixed BOS convention, pinned date 25 Dec 2026, and same tokenization
flags. The new adapter permits at most 12 fixture messages, each ASCII <=512
characters, and at most 7168 tokens. Each manifest is rendered/tokenized twice;
identical manifests in the same checkpoint must yield identical results.
Recapture the prior gated prompt and require exact token identity with the
previous selected array. No completion requests. Preflight and hash binding
follow D5b; these are operator/local process assumptions, not authenticated
server identity. Output is a new JSON file only after successful capture;
existing files are not overwritten. The exclusive write is not crash-atomic.

For each arm separately record actual prompt token count and conditional
work `len(P)-min(LCP(P,K),len(P)-1)`. At the first checkpoint, no reuse.
On later steps K is that arm's preceding submitted prompt. Also report lower
and upper modeled new-work bounds if the entire preceding prompt remains
resident with an unknown suffix of up to the existing replay N_PREDICT=128
tokens. The aggregate delta interval subtracts opposing bounds conservatively;
it is not a confidence interval. A `suffix_safe` flag tests the existing
sufficient pointwise dominance condition for a candidate versus its local
retain-new alternative. Selection uses the prior-only gate, NOT this flag.
Suffix length/content, cache eviction, token shifting, and actual residency
are not observed. No measured prefill time, task accuracy or latency claim.

The simple dedup baseline is intentionally strong: within these restricted
fixtures it can match the native structural planner. A tie is not evidence
of added computational value; native lifecycle/evidence checks are separate
engineering properties. Do not infer novelty or general semantic savings.

## Qualification and continuation

Mock transport tests cover both BOS modes, all decision prefixes, six
rendering/token mutations, invalid native input, prefix-loss rejection and
conditional work arithmetic. Mock IDs are ASCII bytes, not Llama tokens.
Actual-token capture is a separate operator step. D6b must add explicit
invalidation/restoration, historical-deletion comparison, longer and diverse
trajectories, and held-out registration; no completion or production claims
until D7. The production engine and native library algorithms are unchanged.
