# Demo

A walkthrough from a fresh clone, in about ten minutes.

## 1. Build

You need Qt 6.8 or newer with the Qt Shader Tools module, CMake 3.21 or newer, and a C++20 compiler (GCC 13, Clang 16 or
MSVC 2022). On Debian or Ubuntu, Qt Quick also needs `libgl-dev libegl-dev libxkbcommon-dev`.

```sh
git clone https://github.com/0xNoramiya/openui-qt.git && cd openui-qt
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.8.3/gcc_64 -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

This builds the core, the QML module, four examples, the CLIs and the tests.

## 2. Watch a response stream in: `openui-replay`

```sh
build/examples/replay/openui-replay
```

It plays the bundled streams from `examples/streams` into a `Renderer`: a dashboard, a booking
form and a 500-statement report.

- The left pane renders the response. The right pane shows the raw OpenUI Lang as it arrives.
- The bottom line shows the chunk count, node count, time to first paint and errors.
- Change the speed with the slider, or switch to the dark theme.

Things to watch for:

- Elements appear as soon as their statement completes, and nothing that is already on screen
  flickers or re-creates itself.
- Tabs follow the tab whose content is streaming.
- Click a KPI card when the stream is done: `onAction` shows the `continue_conversation` event,
  with the card's context.

`openui-replay your-file.oui` plays your own program. A `.jsonl` recording of
`{"t": ms, "text": "chunk"}` lines plays back with its original timing.

## 3. Talk to a model: `openui-chat`

```sh
OPENUI_API_KEY=… build/examples/chat/openui-chat
```

The defaults are OpenUI Cloud (`https://api.thesys.dev/v1`, model `google/gemini-3.6-flash-free`).
Any OpenAI-compatible endpoint works through `OPENUI_BASE_URL` and `OPENUI_MODEL`.

- The system prompt is generated from the chat library, byte-identical to
  `generateSystemPrompt` in the reference.
- Ask for a dashboard, a form or a comparison: the reply renders natively while it streams.
- Buttons and forms in a reply send the next user turn, carrying the message, context and form
  state.
- When a reply has errors, the app sends the correction message back once. The model's fix
  streams in as a patch onto the same reply (edit mode).
- "Show source" under a reply shows the program.

## 4. Extend the library: `openui-custom-component`

```sh
build/examples/custom-component/openui-custom-component
build/examples/custom-component/openui-custom-component --print-prompt | grep -A2 "### Weather"
```

- **From QML:** a `WeatherCard` component, a `@ToFahrenheit` function, and a `get_forecast`
  tool that returns a Promise.
- **From C++:** a `StockTicker` component, a `@Percent` function, and a `get_quote` tool whose
  `QFuture` resolves on a worker thread.
- **The prompt:** the generated system prompt lists the new components, with signatures derived
  from their JSON Schemas.

## 5. The smallest app: `openui-minimal`

```sh
build/examples/minimal/openui-minimal
```

The whole app is one QML file, `examples/minimal/Main.qml`.

## 6. Proof

```sh
ctest --test-dir build --output-on-failure          # all suites (QT_QPA_PLATFORM=offscreen for headless)
build/qt/tests/tst_identity                         # identity stability under streaming
cd conformance && npm ci && node --experimental-require-module run.mjs   # → CONFORMANCE.md
```

[`CONFORMANCE.md`](../CONFORMANCE.md) lists every check against the reference implementation and
explains any divergence.

To fuzz (with clang):

```sh
CC=clang CXX=clang++ cmake -S . -B build-fuzz -DOPENUI_BUILD_QT=OFF -DOPENUI_FUZZ=ON -DOPENUI_SANITIZE=ON
cmake --build build-fuzz --parallel
build-fuzz/fuzz/fuzz_stream fuzz/corpus/stream -max_total_time=60 -rss_limit_mb=2048
```

## 7. The CLIs

```sh
build/cli/openui-parse --library library/openui.json --input examples/streams/dashboard.oui
build/cli/openui-parse --library library/openui.json --input examples/streams/dashboard.oui --chunk-size 3 --check-stream
build/cli/openui-prompt --library library/openui-chat.json > system-prompt.txt
build/cli/openui-prompt --cloud --library library/openui-chat.json     # OpenUI Cloud config block
```
