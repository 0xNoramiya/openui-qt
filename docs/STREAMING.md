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

**Delegates.** Creating QML items dominates the Qt side. Measured with `OPENUI_TRACE_RENDER=1`
(100 of each, created at once): text components ≈ 0.5–0.8 ms each, tables ≈ 3 ms, cartesian charts
≈ 5 ms. While streaming, delegates are created as their statements complete, so the cost is spread
over the stream.

## Limits

A few lines can describe an exponentially large tree (`a1 = Stack([a0, a0])`, `a2 = Stack([a1,
a1])`, …). Fuzzing found such inputs; three limits keep them from exhausting memory:

- evaluation stops after `EvaluationContext::maxElements` (20 000) elements per render and reports
  `tree-too-large` (SPEC_NOTES D14);
- `Renderer.maxNodes` (2 000) caps the delegates one response creates (D15);
- `openui-parse` streams its JSON, so a huge result never sits in memory.

## Tracing

`OPENUI_TRACE_RENDER=1` logs every render: bytes, whether it streamed, time in the core and in
reconciliation, and the node count.
