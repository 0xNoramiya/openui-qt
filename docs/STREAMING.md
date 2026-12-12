# Streaming in openui-qt

A model's response arrives a few characters at a time. openui-qt renders every chunk while it
streams, keeps the result identical to what the reference implementation computes, and never
rebuilds what is already on screen.

## What happens per chunk

```
chunk ──▶ Renderer.response ──(next event-loop turn, coalesced)──▶ render()
            │
            ├─ parseResponseBundle   stored-message markers, Cloud scripts, "is it complete?"
            ├─ StreamParser.set      completed statements cached; only the pending tail re-parsed
            ├─ evaluate              props, $state, @functions; memoized on (result, store, queries)
            ├─ commit                store defaults, query/mutation wiring (skipped while streaming)
            └─ reconcile             keyed diff into Node objects → existing delegates update in place
```

- **Parser.** `openui::StreamParser` splits statements as text arrives. A statement is complete
  once a newline at depth 0 follows it; completed statements are parsed once and cached, and only
  the pending tail is re-parsed. The result after every chunk is the same `ParseResult` that
  lang-core's streaming parser returns for that prefix: the conformance harness checks this for
  every intermediate result of thousands of seeded chunkings (1 to 24 code points, and one code
  point at a time), byte for byte as JSON.
- **Runtime.** `openui::RendererRuntime` is a port of lang-core's `createRendererRuntime`. While
  the response streams (or a framed response is not complete), actions are refused, queries and
  mutations keep their previous wiring, and errors are held back: `onError` receives `[]` once,
  then the real list when the stream ends.
- **Reconciliation.** Each element becomes an `OpenUINode` keyed by its position: the statement
  name for elements in arrays (`root.children[#form]`), the prop path otherwise. A key that
  survives keeps its node and its delegate; only props that changed are written, and lists are
  diffed by key (insert, remove, move rows) so a `Repeater` never recreates surviving rows.

## Guarantees, and how they are tested

| Guarantee | Test |
| --- | --- |
| Every intermediate parse equals lang-core's | `conformance/run.mjs` (streaming area) |
| The final streamed parse equals a one-shot parse of the full text (for complete text; `statementCount` aside, SPEC_NOTES D11) | harness, `fuzz_stream` |
| No delegate that exists is recreated while the rest streams | `tst_identity::streamingNeverRecreatesDelegates` (one code point per chunk) |
| A field the user is typing in keeps focus, text and cursor while an edit streams | `tst_identity::typingSurvivesAStreamingPatch` |
| Store-driven re-renders recreate nothing | `tst_identity::stateChangesNeverRecreateDelegates` |
| Lists growing mid-stream (cards, options) show every row | `tst_identity::listsFollowStreamedRows` |

Text fields are not disabled while streaming (disabling moves focus): keystrokes that would edit
are refused instead, and the shown text follows the store only while the field is unfocused.

## Edit mode

With `Renderer.previousProgram` set, the response is a patch: `mergeStatements(previous, patch)`.
While the patch streams, only its finished statements are merged (`completeStatements`), so a
half-written `root = S…` never replaces the finished root and the tree does not collapse and
rebuild. `Renderer.program` holds the merged program to keep for the next edit.

## Benchmarks

`bench/bench_stream.cpp` feeds programs in 4-character chunks (about one token each) and times
each chunk; `bench/lang-core.mjs` does the same with the reference parser on the same inputs.
Release build, AMD Ryzen 5 6600H, Node 22. µs per chunk, mean / p99.

| Program | Bytes | Chunks | openui-qt parser | openui-qt runtime (parse + evaluate + state) | lang-core parser |
| --- | ---: | ---: | ---: | ---: | ---: |
| card (4 statements) | 138 | 35 | 10.6 / 38 | 16.9 / 25 | 113 / 475 |
| dashboard (≈12 statements) | 595 | 149 | 25.1 / 103 | 37.2 / 102 | 132 / 673 |
| report (≈500 statements) | 38 094 | 9 524 | 1 238 / 3 310 | 1 439 / 4 196 | 1 610 / 4 685 |

Run them with `build/bench/openui-bench` (configure with `-DOPENUI_BUILD_BENCH=ON`) and
`node --experimental-require-module bench/lang-core.mjs`.

**Scaling.** Per-chunk cost grows with the size of the program, in openui-qt as in lang-core: the
reference re-materializes the reachable tree on every chunk (SPEC_NOTES D9), and openui-qt keeps
its results bit for bit. Up to a few hundred statements this stays far below a 16 ms frame. Making
materialization incremental (reusing a completed statement's subtree when nothing it references
changed) is the planned next step; the harness's per-chunk comparison makes it safe to do.

### The Qt side

`OPENUI_TRACE_RENDER=1` logs each update's time in the core and in the renderer's reconcile pass,
which walks the whole tree to update, create and remove items. Release build, AMD Ryzen 5 6600H,
`openui-replay --ui-only` offscreen, mean per update:

| Stream | Nodes | Core | Reconcile |
| --- | ---: | ---: | ---: |
| forms (end) | 40 | 0.25 ms | 1.1 ms |
| dashboard (end) | 44 | 0.29 ms | 2.8 ms |
| report, first 2 KB | | 0.16 ms | 1.3 ms |
| report, 8 to 10 KB | | 1.4 ms | 28 ms |
| report, 17 to 19 KB | | 2.9 ms | 57 ms |
| report, last 2 KB | 902 | 5.7 ms | 99 ms |

Reconcile grows with the tree and dominates for long responses: near the end of the report an update
takes about 0.1 s, so the UI follows the stream about ten times a second and its thread stays busy.
Updates never queue up, because a render that is already pending absorbs later chunks. Making
reconcile skip subtrees whose props did not change is the Qt side of the same next step.

**Delegates.** Creating QML items dominates the Qt side. Measured with `OPENUI_TRACE_RENDER=1`
(100 of each, created at once): text components ≈ 0.5–0.8 ms each, tables ≈ 3 ms, cartesian charts
≈ 5 ms. While streaming, delegates are created as their statements complete, so the cost is spread
over the stream.

## Limits

A few lines can describe an exponentially large tree (`a1 = Stack([a0, a0])`, `a2 = Stack([a1,
a1])`, …), string (`s1 = s0 + s0`, …), amount of work (nested `@Each`) or depth (a state whose
default holds an element that reads it). lang-core has no limits
here; fuzzing found inputs that exhausted memory in every layer, so each layer has one. They are
far above anything a real response needs, and below them the output is identical to lang-core's:

| Layer | Limit | Past it |
| --- | --- | --- |
| Materialization (parser) | 250 000 weight units per parse; the 500-statement report needs ~5 000 | one `program-too-large` issue; the rest is null (SPEC_NOTES D17) |
| Evaluation | 20 000 elements, 500 000 steps, values of weight ≤ 2 000 000 per render (`RendererOptions::limits`); a 1 000-row table takes 43 000 steps | one `tree-too-large` or `evaluation-too-large` runtime error (D14, D17) |
| Nesting | expressions 2 000 levels deep when parsing; 256 nested evaluations (`RendererOptions::limits.maxDepth`), so a tree about 250 levels deep evaluates in full | the rest of the statement reads as null; the innermost prop fails with a `runtime-error` (D19) |
| Renderer | `maxNodes` 2 000 delegates, `maxTextLength` 20 000 characters shown per string | a render error; long text ends in "…" (D15) |
| JSON made from values with shared parts | 16 MiB (`json::kMaxSharedText`): query arguments, an action's item context, `jsonToOpenUI`, values handed to QML | the query fails alone (D18), the action is not sent, `std::length_error`, null (D16) |
| `openui-parse` | `--max-output` 512 MiB of JSON | exit 4; JSONL answers `result-too-large` (D16) |

Weight is a value's size with shared parts counted each time they appear: 1 per node, 1 per 16
bytes of a string. Every array, object and element records it when made, so checking is free.
Shared parts are also why walking, printing and comparing visit each node once (D16): those used
to be exponential too, in lang-core as well.

The materialization budget counts what lang-core would build, not what is built. While a
response streams, its newest statement refers to one that has not arrived, and lang-core
materializes everything above it again at every use; here each statement is materialized once
per context and reused with what it reported (D17), so a chunk of even a pathological response
costs a few milliseconds at most.

## Tracing

`OPENUI_TRACE_RENDER=1` logs every render: bytes, whether it streamed, time in the core and in
reconciliation, and the node count.
