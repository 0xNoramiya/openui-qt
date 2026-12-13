# The one-minute video

A 60-second screen recording: the same model output rendered by OpenUI in a browser and natively
by Qt, typing that survives the stream, the conformance numbers, the arm64 build, and how to get
it.

## Settings

| | |
| --- | --- |
| Resolution | 1920×1080 |
| Frame rate | 60 fps |
| Codec | H.264, `yuv420p`, CRF 18 (`-preset slow`) |
| Theme | light everywhere (`--theme light`; the page is light) |
| Audio | none, or music added in the edit |
| Cursor | hidden, except in shot 3 |

Capture each shot on its own and cut them together. On Linux with X11:

```sh
ffmpeg -f x11grab -framerate 60 -video_size 1920x1080 -i "$DISPLAY" \
  -c:v libx264 -preset slow -crf 18 -pix_fmt yuv420p shot-N.mp4
```

OBS Studio at 1920×1080, 60 fps, with the same encoder settings, works the same on any OS.

## Before recording

Build in Release (see the [README](../README.md#build-this-repository)):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/path/to/Qt/6.8.3/gcc_64
cmake --build build --parallel
```

Record one fresh reply from a real model with `openui-chat`. It needs your API key; any
OpenAI-compatible endpoint works (`OPENUI_BASE_URL`, `OPENUI_MODEL`):

```sh
OPENUI_API_KEY=... build/examples/chat/openui-chat --record /tmp/openui-rec
```

Send this as the first message of a new conversation, so the reply stands alone:

> Plan a 3-day trip to Lisbon for two. Start with a booking form (name, email, travel dates), then
> a table of three hotels with nightly prices, then a short packing checklist.

The form comes first so that shot 3 can type into it while the rest streams in. `openui-chat` can
also send it for you and exit once the reply has rendered (status 0; 3 if the reply has render
errors, 1 if the request failed):

```sh
OPENUI_API_KEY=... build/examples/chat/openui-chat --record /tmp/openui-rec --quit-after-reply \
  --send "Plan a 3-day trip to Lisbon for two. Start with a booking form (name, email, travel dates), then a table of three hotels with nightly prices, then a short packing checklist."
```

When the reply is done, `openui-chat` prints the file it wrote. Check it plays in both renderers
(below), then commit it as the stream every shot uses:

```sh
cp /tmp/openui-rec/chat-*.jsonl examples/streams/recorded.jsonl
```

The first line of the file names the model and the prompt. The key is never written.

The committed `examples/streams/recorded.jsonl` was recorded this way on 2026-12-13, from
`google/gemini-3.6-flash-free` on OpenUI Cloud: 45 chunks over 4.4 s after a 2.5 s wait for the
first token.

## Shots

| Time | On screen | Command |
| --- | --- | --- |
| 0:00–0:08 | Title card, white text on black, centered: **Same model output.** Below it: **Left: OpenUI in a browser. Right: native Qt, no browser.** | Made in the editor (a text layer). |
| 0:08–0:25 | Split screen. Left half: the page playing `recorded.jsonl` in a browser. Right half: `openui-replay` playing the same file. Both start together and fill in chunk by chunk. | See [Shot 2](#shot-2-side-by-side). |
| 0:25–0:38 | `openui-replay` with the source pane, at quarter speed. Mid-stream, a click puts focus in the form's name field; the hotel table and checklist stream in while focus, the cursor and every item stay put. Fields are locked while a reply streams, as in react-ui, so the name is typed once the stream ends. | See [Shot 3](#shot-3-typing). |
| 0:38–0:48 | [CONFORMANCE.md](../CONFORMANCE.md) on GitHub, scrolled to the headline and the language table: **71/71 official spec fixture checks and 167,815 streaming intermediate results, identical to `@openuidev/lang-core` 1.3.0.** | Open `https://github.com/0xNoramiya/openui-qt/blob/main/CONFORMANCE.md`, browser zoom 150%. |
| 0:48–0:58 | The arm64 build: the Linux arm64 CI job (green), then the framebuffer it drew into. Caption: **Built and run on Linux arm64 in CI, straight to the framebuffer. Raspberry Pi steps: docs/EMBEDDED.md.** | See [Shot 5](#shot-5-arm64). |
| 0:58–1:00 | End card: **github.com/0xNoramiya/openui-qt** and, below it in monospace, `FetchContent_Declare(openui_qt GIT_REPOSITORY https://github.com/0xNoramiya/openui-qt.git GIT_TAG v0.1.1)` | Made in the editor (a text layer). |

### Shot 2: side by side

From the repository root:

```sh
python3 -m http.server 8000 &
chromium --app="http://localhost:8000/demo/side-by-side/?clean" \
  --window-position=0,0 --window-size=960,1080 &
build/examples/replay/openui-replay examples/streams/recorded.jsonl \
  --ui-only --theme light --width 960 --height 1080 &
```

Move the Qt window to x = 960 if the window manager doesn't. Start recording, then press R in the
browser window and R in the Qt window. Both skip the model's time to the first token, so each
starts the moment its R is pressed. In the edit, line up the two halves on the first frame where
content appears. [demo/side-by-side/README.md](../demo/side-by-side/README.md) describes the page.

Screen recordings drift and stutter. For frame-exact footage, capture both halves on the same
virtual clock instead: every chunk lands on the same frame in both, whatever the machine's speed.

```sh
QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=2 build/examples/replay/openui-replay \
  examples/streams/recorded.jsonl --ui-only --theme light --width 600 --height 1000 \
  --capture capture-qt --fps 60
cd demo/side-by-side && npm ci && npx playwright install chromium-headless-shell
node capture.mjs --out ../../capture-web --fps 60 --width 600 --height 1000 --scale 2 \
  --expect ../../capture-qt/capture.json
```

Each directory then holds `frame-NNNNN.png` and a `capture.json` (fps, frames, chunks and the frame
each arrived on; the Qt one adds the component and error counts). Encode a directory with
`ffmpeg -framerate 60 -i capture-qt/frame-%05d.png -c:v libx264 -crf 12 -pix_fmt yuv444p qt.mp4`.

### Shot 3: typing

```sh
QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=2 build/examples/replay/openui-replay \
  examples/streams/recorded.jsonl --theme light --speed 0.25 --width 1280 --height 720 \
  --capture capture-typing --fps 60 \
  --type "Ada Lovelace" --type-into traveler-name --focus-at 5 --type-at 18.2
```

At quarter speed the name field arrives 4.3 s in and the stream ends at 17.8 s. The click comes at
5 s, the keys from 18.2 s, as key events at 12 characters a second. `capture.json` records each
event and checks the claims: `focusLostFrames` and `cursorMovedFrames` are 0, and
`itemsDestroyedSinceClick` is 0 of the `itemsAtClick` items on screen. Keys sent while the stream
plays are refused, as in react-ui, and `fieldText` would show it.

### Shot 5: arm64

The `Linux arm64` job of the CI workflow builds on an `ubuntu-24.04-arm` runner, runs every test,
then plays a bundled stream in `openui-replay` offscreen, then with `linuxfb` into the runner's
framebuffer and with `eglfs` through its KMS device. Open the latest green CI run on `main`, film
the job list with `Linux arm64` ticked, then download its `smoke-linux-arm64` artifact and show
`linuxfb-device.png` full screen: the framebuffer's contents, read back from the device.

That run is on a GitHub-hosted arm64 server, not a Raspberry Pi. Say only what CI showed: built and
run on Linux arm64. [EMBEDDED.md](EMBEDDED.md) separates what CI verified from what has not been
tried on real hardware.
