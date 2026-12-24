# Phase 6.1 — Extraction coverage diagnostics and opt-in grammar v2

## Decision and research basis

A candidate recognizer is not a semantic equivalence oracle. Selective
classification motivates measuring errors among accepted examples separately
from coverage (El-Yaniv and Wiener, 2010,
https://www.jmlr.org/papers/v11/el-yaniv10a.html). CheckList motivates targeted
behavioral cases instead of relying on aggregate accuracy (Ribeiro et al., 2020,
https://aclanthology.org/2020.acl-main.442/). LongMemEval supplies a future
external multi-turn memory benchmark (https://github.com/xiaowu0162/LongMemEval).
None of those benchmarks or algorithms is reproduced here.

Keep `extract_preferences` grammar v1 unchanged. The new, opt-in
`extract_preferences_extended` API checks v1 first, then eight additional
literal rules. Existing values, offsets, limits, cursor and ownership contracts
remain unchanged. No role elevation, scope inference, normalization, annotation,
replacement authorization or omission authorization is introduced.

Additional whole-message forms (same exact punctuation, case and allowlists):

- `My programming language of choice is <value>.`
- `I prefer to use <value> for programming.`
- `My database of choice is <value>.`
- `I prefer to use <value> as my database.`
- `My build system of choice is <value>.`
- `I prefer to use <value> as my build system.`
- `I prefer <value> in my editor.` (editor theme allowlist only)
- `I prefer indenting with <value>.`

All new rules produce statement candidates, not change hints. Both APIs
remain sentence-local. The same text can be a real preference or a requested
example depending on earlier turns. Unknown text must remain preserved.

## Reproducible diagnostics

`tests/extraction_evaluation.cpp` contains 44 authored cases, each evaluated
with both APIs: 23 intended positive cases and 21 negatives. A positive is a
scenario containing the specified personal preference; a negative is not such
a preference. A correct match checks field, source value bytes, form, role
and source span. Multi-preference examples are probed for the specified target,
not used to assess complete extraction. The cases were authored alongside the
extension; they are deliberately nonrepresentative and not independent held-out
data. No real user conversation data is included. Counts are scenario-level,
not per-token or per-fact accuracy.

| API | TP | FP | FN | TN | Wrong field/form/value | Precision | Recall |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| v1 | 6 | 1 | 17 | 20 | 0 | 6/7 | 6/23 |
| v2 | 15 | 3 | 8 | 18 | 0 | 15/18 | 15/23 |

The test intentionally reproduces contextual false positives. It checks
known diagnostic counts; passing it is NOT a semantic correctness gate.
All recognized contextual negatives are generated as uncommitted candidates.
No message is omitted. Both APIs have a no-go for automatic annotation or
omission based solely on extraction. The expanded rule set improves recall
on this designed corpus at the cost of more false positives. It is not the
default. Host confirmation remains required.

Run the diagnostics independently on Windows after building:

```powershell
& .\build-msvc-phase61\Release\sco_extraction_evaluation.exe behavior
```

The external consumer exercises both public symbols; the second new CTest
checks cursor, stale revision, budget rejection and existing annotations.

## Remaining gates

Obtain separately labeled, consented or appropriately licensed multi-turn
conversations. Register scope and label policy, adjudicate ambiguity, freeze
held-out splits before changing extraction, report precision/recall by stratum
and measure cost against a semantic model and trusted host events. Include
quoted text, roleplay, chronology, tool metadata, code, corrections, mixed
scopes and other languages. No automatic approval until task-level evidence
and downstream verification justify a restricted policy. A later integrated
pipeline must fail closed on missing authorization or unsupported inputs.
This phase does not establish token savings, production readiness, general
semantic extraction, or compatibility with llama.cpp.
