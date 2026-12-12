# Architecture

openui-qt is three layers. Each one depends only on the one below it.

```
┌──────────────────────────────────────────────────────────────────────────────┐
│ QML module `OpenUI` (qt/qml)                                                 │
│   Renderer · RenderNode · Library · DefaultLibrary · ChatLibrary · Theme     │
│   86 delegates (qt/qml/components) = react-ui's openuiLibrary + chat library │
├──────────────────────────────────────────────────────────────────────────────┤
│ Qt bridge `openui_qt` (qt/src, qt/include/openui/qt): C++, Qt 6.8            │
│   Value ⇄ QVariant/QJSValue/QJsonValue · QtScheduler · keyed Node model      │
│   tool providers: FunctionTools (JS, Promise) · FutureTools (QFuture) ·      │
│                   McpTools (MCP, Streamable HTTP) · ToolSet                  │
├──────────────────────────────────────────────────────────────────────────────┤
│ Core `openui_core` (core): C++20, no Qt                                      │
│   parser (batch + streaming) · materializer + schema validation · evaluator  │
│   store · query manager · actions · errors · edit (merge, serialize)         │
│   stored messages + Cloud bundles · prompt generation · form validation      │
└──────────────────────────────────────────────────────────────────────────────┘
```

## Core (`openui_core`)

A port of `@openuidev/lang-core`, file for file where possible, kept bit-for-bit compatible.

- **Values.** `openui::Value` (`value.hpp`) models JavaScript values: undefined, null, booleans,
  numbers, strings, arrays, and objects that keep JS key order (array-index keys first, then
  insertion order). It also holds elements, ASTs, action plans and `$binding`s. Heavy parts are
  immutable and shared, so copying a Value is cheap and a tree can share subtrees. Strings are
  WTF-8: lone UTF-16 surrogates survive, and JSON writes them as `\udXXX`, as `JSON.stringify` does.
  `+` joins a high half and a low half into the one character they make, as JavaScript does, and
  JSON writes such a pair as that character. Input bytes that are not UTF-8 are kept as they are.
- **JavaScript semantics.** `js.hpp` reproduces what the reference relies on: `Number#toString`,
  `Number(string)`, loose equality, `String()` of arrays and objects, UTF-16 lengths and indexing,
  `localeCompare`.
- **Parsing.** `syntax.cpp` tokenizes and splits statements. `materialize.cpp` resolves
  references, validates props against the library's JSON Schema, and records errors.
  `parser.cpp` builds a `ParseResult`. `StreamParser` caches completed statements and re-parses
  only the pending tail.
- **Runtime.** `evaluator.cpp` evaluates expressions, built-in functions (`@Count`, `@Each`, …),
  action plans and props. `runtime.cpp` (`RendererRuntime`) owns one message: the parser, the
  `Store`, the `QueryManager`, the error reporter, and the render → mount/commit lifecycle of
  lang-core's `createRendererRuntime`, including its memo slots, now expressed as generation
  counters.
- **Async without JavaScript.** lang-core `await`s tool calls. Here a `ToolProvider` completes
  through a callback, and every completion is re-posted through a `Scheduler`. A provider that
  answers synchronously therefore still completes after the caller returns, as a resolved Promise
  would, and the order of effects matches the reference. Callbacks hold weak references, so a
  disposed runtime is never called back. Tests and the CLI use `ManualScheduler`, a deterministic
  loop; Qt uses `QtScheduler`, which runs on the event loop.
- **Everything else.** `mergeStatements` for edit mode, `parseMessage` and `buildMessage` for
  stored messages, `parseResponseBundle` for Cloud scripts, form `validate`, `generatePrompt`,
  `generateSystemPrompt` and `generateCloudConfig` for prompts, and `enrichErrors` and
  `formatCorrectionMessage` for errors.

Where the reference and its documentation disagree, the source wins. Every such case, and every
deliberate divergence, is listed in [SPEC_NOTES.md](SPEC_NOTES.md).

## Qt bridge (`openui_qt`)

- **`OpenUIRenderer`** (QML `Renderer`, a QQuickItem) drives a `RendererRuntime` the way
  lang-core's headless driver does. Property changes and store or query notifications schedule
  one render on the next event-loop turn; several changes coalesce into one render.
- **Keyed model.** After each render, the reconciler walks the evaluated tree:
  - Each element maps to an `OpenUINode`, keyed by its path. Array items use the statement name
    when they have one, so streamed insertions do not shift keys.
  - Props live in a `QQmlPropertyMap`, and only changed keys are written.
  - Child elements become Nodes; arrays of elements become `OpenUINodeList`, a list model diffed
    by key.
  - Action plans and bindings become stable `OpenUIValueHandle`s.
  - Nodes, lists and handles that leave the tree are deleted.
- **`OpenUIRenderNode`** (QML `RenderNode`) hosts the delegate for one Node. It creates the
  delegate once per component type, and the delegate's bindings follow the Node's props from
  then on. It is also the delegate's hooks object, `ui`, the QML counterpart of react-lang's
  hooks:

  | react-lang | QML (`ui.`) |
  | --- | --- |
  | `useStateField(name, value)` | `stateField(name, value)` → `{ value, setValue(v), isReactive }` |
  | `useTriggerAction()` | `triggerAction(label, action, itemContext?)` |
  | `useIsStreaming()` | `isStreaming` |
  | `useIsQueryLoading()` | `isQueryLoading` |
  | `useFormName()` | `formName` (from the nearest `FormScope`) |
  | `useFormValidation()` | `formValidation` (`registerField`, `validateField`, `validateForm`, `errors`) |
  | `useSetDefaultValue(...)` | `setDefaultValue(componentType, name, existing, default)` |
  | `useGetFieldValue` / `useSetFieldValue` | `getFieldValue(name)` / `setFieldValue(type, name, value)` |

- **Library.** `OpenUILibrary` (QML `Library`) merges three sources: a library dump (JSON Schema
  plus the prompt spec), an optional `base` library, and definitions added in QML
  (`ComponentDefinition`, `FunctionDefinition`, `ActionDefinition`) or C++ (`addComponent`,
  `addFunction`, `addAction`). Prompt signatures for new components come from their JSON Schema
  through `signatureFromSchema`, which reproduces lang-core's Zod-derived signatures exactly for
  all 166 react-ui components.
- **Tools.**
  - `FunctionTools` runs JavaScript functions that return a value or a Promise.
  - `FutureTools` runs C++ functions that return `QFuture<QJsonValue>`.
  - `McpTools` speaks MCP over Streamable HTTP: `initialize`, then `tools/call`, with JSON or
    SSE replies and session ids.
  - `ToolSet` routes each call to the first provider that has the tool.

## QML module (`OpenUI`)

- **Delegates.** One file per react-ui component in `qt/qml/components`, named after the
  component. Each declares `node`, `props` and `ui`. Behavior follows react-ui's genui wrappers:
  what is stored, when, and under which form; validation timing; auto-follow in Tabs, Accordion
  and SectionBlock while streaming. The look follows react-ui's tokens, described in
  [react-ui-visual.md](react-ui-visual.md).
- **Theme.** A singleton holding react-ui's light and dark tokens, Inter (bundled), and the chart
  palette. `Theme.mode` is `system`, `light` or `dark`.
- **Icons.** All 1 912 lucide names react-ui can load are bundled as SVG path data. Unknown names
  resolve as react-ui resolves them: kebab-case candidates, word-order permutations, prefixes, the
  category fallback, then `circle-dot`.
- **Helpers in `qt/qml/private`.** Shared building blocks: flex stacks, card blocks, buttons, text
  fields, and chart primitives drawn with Qt Quick Shapes.

## Custom native items

A component's delegate can be a C++ `QQuickItem` that draws with the scene graph, for content QML
does not draw well: image or video viewports, plots, maps, anything that wants its own GPU
pipeline. `examples/custom-item` shows the whole path with `ImageViewport(source, zoom?,
brightness?, contrast?)`, an image drawn by a `QSGMaterial` shader.

1. **The item.** An ordinary `QQuickItem` with `QML_ELEMENT`, `ItemHasContents` and
   `updatePaintNode`. Build its shaders with `qt_add_shaders(... BATCHABLE ...)`: the scene graph
   batches materials and needs the batchable vertex variant.
2. **The delegate.** A QML file whose root object is the item, declaring `node`, `props` and `ui`
   like every delegate. It maps props to the item's properties and does nothing else. The item is
   the delegate, so the renderer keeps that C++ object for as long as the element exists.
3. **Registration.** `OpenUILibrary::addComponent(name, description, schema, delegate, bindable)`
   adds it to the library and the system prompt. Props listed as bindable accept `$variables`
   and appear as `$binding<...>` in the signature.
4. **Two-way state.** In the delegate, `ui.stateField(name, props.zoom)` reads the bound
   `$variable` and writes it with `setValue`. Let the item ask rather than change itself: on a
   drag, `ImageViewport` emits `adjustRequested(zoom, brightness)` and the delegate writes the
   fields. `$state` stays the only source of truth, so a `Button` running `@Set($zoom, 2)`, a
   readout using `$zoom` and the item never disagree.

Two things to know. A static QML module's target name must differ from the app's even after `-`
becomes `_`, because rcc names resources after the target and one set silently replaces the
other. The software scene graph does not draw custom materials, so test the pixels on a GPU
backend; `tst_custom_item` checks them under Xvfb with Mesa's OpenGL
(`custom_native_item_gpu`).

## Testing

| What | Where | Checks |
| --- | --- | --- |
| Reference conformance | `conformance/run.mjs` → `CONFORMANCE.md` | parse, every streaming intermediate, edit, prompts (including Cloud), stored messages, against `@openuidev/lang-core` |
| Official fixtures | `core/tests/fixtures_runner.cpp` | `spec/fixtures/1.0`, including interactions (events, state, tool calls) |
| Unit tests | `core/tests/unit` | lang-core's vitest suites, ported |
| Signatures | `core/tests/signature_check.cpp` | schema-derived signatures equal Zod-derived ones |
| Identity | `qt/tests/tst_identity.cpp` | no delegate recreated while streaming; focus, text and cursor survive |
| Custom native item | `examples/custom-item/tests` | a C++ `QQuickItem` component is created once while streaming; `$state` binds both ways; shaders baked for every API; pixels on OpenGL |
| Fuzzing | `fuzz/` (libFuzzer, ASan, UBSan) | six targets with invariants; committed corpora |
