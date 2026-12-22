# Status (updated 2026-12-22, Milestone 2 IN PROGRESS — not complete)

## Blocker
- `env-report.txt` from `scripts/inspect-windows-env.ps1` has not been received. The Windows architecture for the RTX 5070 (task 3 of Milestone 2) is therefore **not confirmed**; CPU/GPU/RAM/USB/NIC facts remain user-stated only.

## Implemented
- `protocol/` C++17 library: framing, validating incremental parser, payload codecs (HELLO, HELLO_ACK, VIDEO_CONFIG, VIDEO_FRAME, PING/PONG, BYE).
- `ss_gen`: synthetic stream generator (test sender). Streams an ffmpeg-made H.264/HEVC Annex-B file (testsrc2, burned-in frame counter) at real-time pace over real TCP; answers pings. **It is a test sender, not an iPhone.**
- `ss_recv`: protocol-level receiver test tool: handshake, validation, arrival-timing stats, ping/pong clock-offset estimate, writes received access units to a file. **It does not decode or render.**
- CI workflow `.github/workflows/protocol.yml` (Linux + Windows).

## Tested (on a Linux cloud machine, loopback, 2 cores)
- 27 unit checks incl. malformed input, sequence rules, 40k fuzz iterations — pass under ASan+UBSan.
- Loopback 1280x720@60, 3 s, H.264 and HEVC, both connection directions: 180/180 frames, **byte-identical** to source, decodable by ffprobe (180 frames), avg 59.99 fps, inter-arrival stddev ~0.25-0.28 ms, one-way estimate p95 ~0.27 ms (same-machine clock, so this validates the method only — it says nothing about real Wi-Fi/USB latency).

## NOT done / NOT tested
- Windows decode (D3D11VA/NVDEC), SW fallback, D3D11 rendering, preview window, fullscreen/resize, stats overlay, CPU/GPU usage measurements: **not started** (blocked on PC report; also cannot be built or run in this Linux workspace).
- Windows (Winsock) build of the protocol tools: workflow added, result not yet checked.
- Anything on the iPhone: nothing built; the iPhone connection does not exist yet.

## Known limitations
- All Milestone 1 limitations still apply (50 MB extension cap, 60 fps ReplayKit cap reported, DRM, etc.).

## Outstanding bugs
- None known.
