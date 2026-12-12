# Side by side: the same stream in a browser and in Qt

`index.html` plays a recorded stream with OpenUI's own React renderer, the prebuilt
[`@openuidev/browser-bundle`](https://www.npmjs.com/package/@openuidev/browser-bundle) 0.2.4
(`window.__OpenUI`: `React`, `createRoot`, `Renderer`, `openuiChatLibrary`). `openui-replay` plays
the same file natively. Both read the recording the same way and keep the same schedule: the first
chunk at once, then each chunk after its recorded delay. Neither waits out the model's time to the
first token.

```sh
python3 -m http.server 8000      # from the repository root
# browser: http://localhost:8000/demo/side-by-side/
build/examples/replay/openui-replay examples/streams/recorded.jsonl --ui-only
```

Press R in either window to play again.

| Query parameter | |
| --- | --- |
| `stream` | the `.jsonl` to play, relative to the page (default `../../examples/streams/recorded.jsonl`) |
| `speed` | playback speed, like `openui-replay --speed` |
| `autoplay` | play as soon as the stream loads |
| `clean` | hide the header and footer, for screen recording |

A page opened from `file://` cannot fetch the recording; pick it with the file input instead.

Record a stream with `openui-chat --record DIR` (see [docs/VIDEO.md](../../docs/VIDEO.md)). The
first line of a recording is metadata (`library`, `model`, `prompt`, `recorded`); every other line
is `{"t": ms since the request, "text": chunk}`. The browser bundle has only the chat library, so
the recording must be a chat reply, as `openui-chat` writes. Record the first reply of a
conversation: later ones can be edit-mode patches that need the reply before them.

The bundle loads from jsDelivr with Subresource Integrity hashes of the npm package's files, so the
browser refuses it if the bytes differ. Bundle 0.2.4 was published on 2026-11-26, built from
react-lang 1.2 and react-ui 0.20; openui-qt's conformance oracle is lang-core 1.3.0. The page is a
visual comparison; [CONFORMANCE.md](../../CONFORMANCE.md) is the exact one.
