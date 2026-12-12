# openui-qt

**Generative UI for Qt.** An LLM writes [OpenUI Lang](https://github.com/thesysdev/openui); your Qt 6 app renders it as native Qt Quick components while it streams.

![A response streaming into native Qt Quick components](docs/images/streaming.gif)

openui-qt is a C++20 port of OpenUI's reference runtime, plus a QML renderer with native versions of all 86 components in OpenUI's `react-ui` library:

- **The core** (`openui_core`, no Qt dependency) parses, validates, evaluates and edits OpenUI Lang exactly as `@openuidev/lang-core` does. The conformance harness compares 77,000+ checks byte for byte against the reference, including every intermediate result while streaming.
- **The QML module** (`OpenUI`) renders as the text arrives. Existing components are never recreated, so state like scroll position stays put. A test proves that focus, cursor and half-typed input survive the rest of the stream.
- **It's for real apps:**
  - `Query()` and `Mutation()` against JavaScript, C++ (`QFuture`) or MCP tools.
  - Forms with validation.
  - Two-way `$bindings`.
  - Actions delivered to your app.
  - Edit mode, where a reply patches the previous one.
  - Light and dark themes.
  - System prompts byte-identical to the reference.

| | |
| --- | --- |
| ![Dashboard, light](docs/images/dashboard-light.png) | ![Dashboard, dark](docs/images/dashboard-dark.png) |

## Try it without building anything

Download `openui-replay` for Linux (AppImage), macOS or Windows from the [latest release](https://github.com/0xNoramiya/openui-qt/releases/latest). Run it and watch bundled responses stream into native components. `openui-chat` is there too; set `OPENUI_API_KEY` and chat with a model. On Linux the AppImage uses the system's OpenGL library; if it reports `libOpenGL.so.0` missing, install it (`sudo apt install libopengl0` on Debian and Ubuntu).

## Quick start

```qml
import QtQuick
import OpenUI

Renderer {
    library: DefaultLibrary           // react-ui's component library, native
    response: modelOutputSoFar        // grows while the model streams
    isStreaming: stillStreaming
    toolProvider: ({ get_weather: args => fetchWeather(args.city) })   // Query()/Mutation() tools
    onAction: event => sendNextTurn(event.humanFriendlyMessage, event.formState)
    onErrorsChanged: if (correctionMessage) askModelToFix(correctionMessage)
}
```

The system prompt comes from the same library: `DefaultLibrary.systemPrompt()`. `ChatLibrary` is the chat variant, whose root is `Card`.

### Add it to a CMake project

With FetchContent:

```cmake
include(FetchContent)
FetchContent_Declare(openui_qt GIT_REPOSITORY https://github.com/0xNoramiya/openui-qt.git GIT_TAG v0.1.0)
FetchContent_MakeAvailable(openui_qt)
target_link_libraries(myapp PRIVATE openui::qt openui::qtplugin)
```

Or install it (`cmake --install build --prefix /opt/openui`) and use `find_package(OpenUIQt REQUIRED)` with the same targets. Core-only users link `openui::core`.

The module is a static QML plugin. Its QML, fonts, icons and library specs are compiled in, so there is nothing to deploy. Import it once in `main.cpp`:

```cpp
#include <QtQml/qqmlextensionplugin.h>
Q_IMPORT_QML_PLUGIN(OpenUIPlugin)
```

### Build this repository

You need Qt 6.8+, CMake 3.21+ and a C++20 compiler. Linux also needs `libgl-dev libegl-dev libxkbcommon-dev`.

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.8.3/gcc_64
cmake --build build --parallel
ctest --test-dir build                      # set QT_QPA_PLATFORM=offscreen on a headless machine
build/examples/replay/openui-replay         # watch bundled responses stream in
```

[docs/DEMO.md](docs/DEMO.md) walks through everything in ten minutes.

## Examples

| Example | What it shows |
| --- | --- |
| [`minimal`](examples/minimal/Main.qml) | One QML file: a `Renderer` fed a streaming program |
| [`replay`](examples/replay) | Bundled or recorded streams, the raw source beside the UI, timing, a frame dump for GIFs |
| [`chat`](examples/chat) | An OpenAI-compatible SSE chat. It uses a generated system prompt, turns actions into the next user turn, sends errors back to the model and merges its fix with edit mode, and has a source pane. Set `OPENUI_API_KEY`, and optionally `OPENUI_BASE_URL` (default OpenUI Cloud) and `OPENUI_MODEL` |
| [`custom-component`](examples/custom-component) | Components, functions and tools added from QML and from C++, and the prompt they produce |
| [`custom-item`](examples/custom-item) | A C++ `QQuickItem` drawn with a scene-graph shader, registered as a component, with `$state` bound both ways ([how](docs/ARCHITECTURE.md#custom-native-items)) |

## What's supported

| OpenUI | openui-qt |
| --- | --- |
| Language: statements, components, `$state`, expressions, `@functions`, `@Each`, `Query`, `Mutation`, action plans | ✅ identical results, checked against lang-core |
| Streaming parser, with every intermediate result | ✅ identical to lang-core at every chunk |
| JSON Schema validation, errors with source, code, message, statementId, hint and severity, held until the stream ends | ✅ |
| Correction message for the model (warnings skipped) | ✅ `Renderer.correctionMessage` |
| Stored-message markers (`]]>openui:content` …) and Cloud script bundles | ✅ |
| Edit mode (`mergeStatements`) | ✅ `Renderer.previousProgram`; merges only complete statements while streaming |
| `generatePrompt`, `generateSystemPrompt`, Cloud config | ✅ byte-identical |
| Actions: ToAssistant, OpenUrl, Run, Set, Reset, custom actions, legacy configs | ✅ the full `ActionEvent` |
| Queries and mutations: caching, refetch on dependency change, refresh intervals, waiting on other queries, errors | ✅ |
| Tool providers | ✅ JavaScript (value or Promise), C++ `QFuture`, MCP (Streamable HTTP), `ToolSet` |
| Forms: field state, validation rules, required, form-scoped state | ✅ |
| react-ui components (82 + 4 chat) | ✅ native QML, same names, props and prompt spec |
| Delegate API (`useStateField`, `useTriggerAction`, `useIsStreaming`, …) | ✅ `ui.stateField()`, `ui.triggerAction()`, `ui.isStreaming`, … ([table](docs/ARCHITECTURE.md#qt-bridge-openui_qt)) |
| Custom libraries | ✅ in QML (`Library { ComponentDefinition {…} }`) or C++ (`addComponent`) |
| Light/dark themes, high DPI | ✅ react-ui's tokens; vector icons and charts |

## How it is checked

- **[CONFORMANCE.md](CONFORMANCE.md):** every check against `@openuidev/lang-core`, generated by [`conformance/run.mjs`](conformance/run.mjs). It covers:
  - one-shot parses of docs programs, edge cases and seeded mutations
  - streaming at random chunkings and one code point at a time, comparing every intermediate result
  - edit merges
  - system prompts
  - stored messages
  - the official `spec/fixtures/1.0` cases, including interactions
- **Unit tests:** lang-core's own suites, ported to C++ (209 cases).
- **Identity test** ([`qt/tests/tst_identity.cpp`](qt/tests/tst_identity.cpp)):
  - streaming one code point at a time never recreates a delegate
  - typing survives a streaming edit, with focus, text and cursor intact
  - lists growing mid-stream show every row
- **Fuzzing:** six libFuzzer targets under ASan and UBSan, with committed corpora (5,400 inputs).
- **CI:** Linux (GCC and Clang), macOS and Windows, plus conformance, fuzzing, clang-tidy and clang-format.

[SPEC_NOTES.md](docs/SPEC_NOTES.md) records every place where the reference's source and its docs disagree (the source wins), and every deliberate divergence.

## Known gaps

- **Streaming scales with program size.** Per-chunk work grows with the program, as in the reference: about 25 µs per chunk for a dashboard, about 1.2 ms for a 500-statement report ([STREAMING.md](docs/STREAMING.md)). Incremental materialization is the next step.
- **Charts are drawn natively, not with react-ui's d3/SVG code.** Scales, ticks, curves, colors and number formats are ported. Some interactions are simplified: the "N more" legend collapse, scroll buttons in horizontal bar charts, and the pie legend's "Show more".
- **Markdown uses Qt's renderer** (CommonMark with GFM). There is no KaTeX math, and `[n]` citations aren't linked to the chat Card's sources.
- **CodeBlock highlighting is a small tokenizer** with VS Code colors, not Prism.
- **DatePicker stores ISO date strings**, which survive saved state, where react-ui stores `Date` objects (SPEC_NOTES D13).
- **OpenUI Cloud scripts are read but not run.** Their revision triggers refetches, but executing script code needs Cloud.
- **Protective limits** keep a hostile or broken response from exhausting memory or stalling a stream: a few lines can describe an exponentially large tree. Parsing, evaluation, the renderer, JSON made from shared values and the CLI each have a budget far above real responses, with identical output below it; a query that cannot be evaluated fails alone instead of taking the app down ([STREAMING.md](docs/STREAMING.md#limits), SPEC_NOTES D14–D18).

## Docs

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): layers, the keyed model, async without JavaScript, the delegate API
- [docs/STREAMING.md](docs/STREAMING.md): the per-chunk pipeline, its guarantees, benchmarks
- [docs/DEMO.md](docs/DEMO.md): a guided tour
- [docs/SPEC_NOTES.md](docs/SPEC_NOTES.md): spec notes and divergences
- [docs/react-ui-visual.md](docs/react-ui-visual.md): the react-ui reference the components follow

## License

MIT ([LICENSE](LICENSE)). Inter is under the SIL OFL, lucide icons under ISC.
