# Plan and status

The plan this project was built from, and where it ended up. The architecture as built is in
[ARCHITECTURE.md](ARCHITECTURE.md).

## Principles (unchanged)

1. **Port, don't reinvent.** `openui_core` mirrors `@openuidev/lang-core` module for module, and
   every behaviour traces to the reference source or to a note in [SPEC_NOTES.md](SPEC_NOTES.md).
2. **The oracle decides.** Correct means the same JSON as `@openuidev/lang-core` 1.3.0. The
   official `spec/fixtures/1.0` suite and our own corpus run against both.
3. **Streaming identity is a data-structure property.** Every element has a stable key, so the
   Qt layer reconciles in place instead of rebuilding.

## Build order

| Step | Status |
| --- | --- |
| 1. Core value and JavaScript semantics; JSON that keeps key order | done |
| 2. Lexer, splitter, autoClose, expressions, preprocess | done; parser.test.ts ported |
| 3. Schema compile, materialize, validation, `openui-parse`, conformance harness | done |
| 4. Streaming parser, with every intermediate result checked | done |
| 5. Evaluator, store, query manager, actions, runtime, errors, messages, merge | done. Interaction fixtures run in `openui-fixtures`, not through a CLI flag as first planned |
| 6. Prompt generation, including Cloud config | done; byte-identical |
| 7. Qt bridge, `Renderer`, keyed reconciliation, identity test | done |
| 8. Component library in QML, light and dark themes | done: all 86 components of react-ui's two libraries, not the ~70 first estimated |
| 9. Examples: minimal, replay, chat, custom-component | done |
| 10. Fuzzers, benchmarks, CI, docs, CONFORMANCE.md | done |

## What changed from the plan

- **Charts** are drawn with Qt Quick Shapes, porting react-ui's own d3 and SVG code: scales,
  ticks, curves, palette and number formats. The plan named Qt Graphs. react-ui does not use
  Recharts or a chart library, so a direct port matches it more closely.
- **Protective limits** were added after fuzzing found programs that describe exponentially large
  trees (SPEC_NOTES D14 and D15).
- **Text inputs** are not disabled while streaming. Disabling them would drop focus; edits are
  refused at the keyboard instead.

## Risks, revisited

- `localeCompare` is a portable approximation of ICU root collation. The corpus has no case where
  it differs from the reference, and any future difference will show up in CONFORMANCE.md.
- Prompt text is byte-identical on every option set the harness tries, including Cloud mode.
- Windows (MSVC) and macOS have only been compiled in CI, not locally.

## Next

1. **Incremental materialization.** Today per-chunk cost grows with program size, as in the
   reference ([STREAMING.md](STREAMING.md)). The plan is to reuse a completed statement's subtree
   when nothing it references changed. The harness's per-chunk comparison makes this safe to try.
2. **Chart interactions** still missing from react-ui: the "N more" legend collapse, scroll buttons
   in horizontal bar charts, and the pie legend's "Show more".
3. **Markdown parity:** math, and `[n]` citations linked to a chat Card's sources.
