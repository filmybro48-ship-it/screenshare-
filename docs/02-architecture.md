# Architecture

## Component diagram

```
 iPhone (Swift)                                           Windows 11 (C# WinUI 3 + C++ media core)
┌─────────────────────────────────────────┐              ┌──────────────────────────────────────────────┐
│ Host App (SwiftUI)                      │              │ UI (WinUI 3)                                 │
│  - settings, PC list, stats, start btn  │              │  - device list, preview, stats, record, ...  │
│  - RPSystemBroadcastPickerView          │              └───────────────▲──────────────────────────────┘
├────────────── App Group IPC ────────────┤                              │ events / commands (no media on UI thread)
│ Broadcast Upload Extension (<50 MB)     │              ┌───────────────┴──────────────────────────────┐
│  CaptureEngine  (ReplayKit samples)     │              │ Connection Manager / Config / Discovery      │
│  Encoder        (VideoToolbox H.264/HEVC)│             └──────┬───────────────────────┬───────────────┘
│  AudioEngine    (audioApp / audioMic→AAC/Opus)│              │                       │
│  Transport      (Network.framework / TCP)│◄── Wi-Fi ───►│ Transport (TCP/TLS; usbmuxd client)│
│  Discovery      (Bonjour)               │◄── USB (usbmuxd tunnel) ──►│                       │
│  Connection mgr (pair, reconnect, ABR)  │              ┌──────▼───────────────────────▼───────────────┐
└─────────────────────────────────────────┘              │ Media core (C++): Jitter queue → Decoder     │
                                                         │  (D3D11VA/NVDEC | SW fallback) → Renderer    │
 Shared: docs/03-protocol-draft.md                       │  (D3D11) ; Audio (WASAPI) ; Recorder (mux /   │
                                                         │  NVENC) ; Stats ; Virtual camera (later)      │
                                                         └──────────────────────────────────────────────┘
```

## Separation rules (from your brief)
- UI never touches sockets or decoders; it talks to a `SessionController` via commands/events.
- Each of capture / encoder / transport / decoder / renderer / audio / recorder / discovery / connection / config is its own module with an interface and unit tests.
- Protocol is the only coupling between iPhone and Windows.

## Repo layout (proposed, created in later milestones)
```
/docs                     reports, protocol, status
/protocol                 spec + test vectors (shared)
/windows/App              WinUI 3 UI
/windows/MediaCore        C++ decode/render/record
/windows/Tests
/ios/ScreenShareApp       SwiftUI host app
/ios/BroadcastExtension   capture + encode + send
/ios/Shared               protocol codec (Swift package, unit-testable on macOS CI)
/.github/workflows        ios-build.yml, windows-build.yml
/scripts                  environment inspection, tools
```

## Key decisions log
| # | Decision | Reason | Revisit when |
|---|---|---|---|
| D1 | ReplayKit broadcast extension for capture | Only public system-wide capture path | — |
| D2 | VideoToolbox encode inside extension | Extension receives raw frames; 50 MB cap forbids buffering | Memory profiling |
| D3 | TCP first, same protocol for USB and Wi-Fi | usbmuxd is TCP-only; reliability | Measured loss/jitter on Wi-Fi |
| D4 | D3D11VA decode first, NVDEC SDK optional | Zero-copy on GPU, less code | If decode time > budget |
| D5 | Stream-copy recording by default | No quality loss, no extra GPU load | User wants different res/bitrate → NVENC |
| D6 | Virtual camera deferred to M8 | Your brief | — |
