# D5b — restricted rendering and tokenization bridge (0.9.3)

Baseline `c21b7aca8592ec96580f77fe7952a6c317997ceb`. Operator reports
204/204 MSVC tests, three gate allocation positions and successful installed
consumer. D5b is a benchmark-only increment, not a runtime/API modification.

## Scope and trust boundary

Four authored, two-checkpoint Llama-3.1 fixtures: authorized repeat, withheld
authorization, different version (same text), and a protected repeat. One
logical field is mapped to one standalone role/content message. Snapshot
metadata and authorization are host-only exact identity checks, not text
injected into the model. The snapshots are explicitly inert application data;
this contract does not apply to normal user repetition, instructions, tool
results, arbitrary JSON, binary data, or general chat templates.

The native fixture bridge commits a **simulated** prior retain-new plan,
admits the next batch including a fixed assistant answer, and prepares both
retain-new and project-new plans. The latter may omit source 5 only in the
repeat case, directly witnessed by source 2. Python independently checks
the entire role/content sequence, source IDs and witness list against its
own registry. The supplied manifest is the wire source; no text rewriting,
placeholder substitution, or removal from the committed prefix is allowed.
The native gate reconstructs the identical fixture on assessment, checks
its typed manifests and active witnesses, and returns a read-only shadow
verdict. This is a trusted local test bridge, not remote proof or a generic
adapter. No generation is requested, and the fixture assistant answer is
not a model output.

## Actual template/token measurement

Pin the existing Llama-3.1 model blob SHA-256 and engine revision; use the
existing strict sequential server preflight (idle single slot, context 8192,
non-speculative, reported model path/build). Record local executable hashes,
runner module hashes, operator source tree, observed server and settings in
a common SHA-256 configuration binding. Pin `date_string=25 Dec 2026`.
The exact expected role markers, EOTs, date prefix, all literal ASCII
message bytes, and terminal assistant header are checked byte-for-byte as
strings. Only the explicit optional initial BOS variant is supported, and
its presence must remain constant. Any other actual template shape rejects;
this is a narrow hypothesized complete shape based on the earlier observed
Llama template prefix, not yet confirmed against the live server. Do not
weaken to substring checks on mismatch. Inspect the diagnostic and qualify
any necessary correction independently.

Tokenize each exact prompt with add_special=false, parse_special=true,
with_pieces=false; cap arrays at 7168 nonnegative signed-32-bit IDs. Render
and tokenize every manifest twice and require exact identity. Record prompt
strings, arrays and LCPs in the new exclusive output file. The native gate
receives those exact arrays via bounded stdin and is compared to an
independent Python one-step work calculation. This checks transport and
arithmetic, not correctness of the engine's vocabulary implementation or
that the file hashed is the process actually serving requests. The operator
must isolate the test server. Existing HTTP socket timeouts are not a total
wall-clock deadline. No request is sent to a completion endpoint.

## Cache interpretation

For both alternatives the modeled resident sequence is the previously
rendered prompt only; actual generated suffix, eviction, shifting, other
requests, and engine residency are unobserved. The gate's reuse is capped at
prompt length minus one. A positive verdict is conditional on this exact
hypothetical state, not a real slot reservation. Report the actual token
LCP to the prior prompt rather than assuming logical prefix stability.
Only the authorized case may pass; lack of savings/prefix regression must
reject even there. The three controls must have identical original and
candidate token arrays and no new omission. No live authorization, measured
latency, actual task accuracy, or trajectory benefit is claimed.

## Tests and next gate

The protocol test uses a deterministic mock transport with character IDs,
not real model token IDs. Both supported BOS shapes, date/role/text/output
corruption, token drift, BOS drift, invalid tokens and bounded native input,
unsupported field syntax, and prefix-loss rejection are exercised. Real
model capture remains a separate operator qualification. D6 must extend to
multi-checkpoint trajectories, restore/recovery costs, and compare full
history, simple authorized ingestion deduplication and projected paths.
D7 independently measures inference quality and real work/latency; D8 decides
whether further native engine integration is justified. No upstream changes.
