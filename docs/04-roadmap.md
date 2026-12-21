# Roadmap (revised for your setup: Windows PC + GitHub macOS runners)

| M | Goal | Done means (verified) | Hardware test needed |
|---|---|---|---|
| 1 | Research & feasibility | This report accepted; env script output reviewed | Run PC inspection script |
| 2 | Windows receiver | Builds in CI (Windows runner) and on your PC; accepts a **synthetic test stream** (test tool sends H.264 file over the protocol); shows real decoded video, stats, HW-decode indicator | PC only |
| 3 | iPhone capture | CI-built IPA installs on your phone; broadcast starts; **measured** frame size/fps logged and shown | iPhone |
| 4 | Wireless | iPhone → PC over LAN, discovery + pairing + reconnect; measured latency/loss | iPhone + PC |
| 5 | USB | usbmuxd tunnel proven with extension listener; throughput + latency measured; fallback to USB tethering if it fails | iPhone + PC + cable |
| 6 | HW accel | VideoToolbox tuning; D3D11VA/NVDEC decode timings | both |
| 7 | Audio + recording | A/V sync measured; recordings play back in VLC | both |
| 8 | OBS / virtual camera | OBS window capture workflow documented; then `MFCreateVirtualCamera` | PC |
| 9 | Optimise & test | 30-min stability, thermal, reconnect tests | both |
| 10 | Release | Windows installer; IPA signed per your account choice | both |

## CI plan (GitHub Actions)
- `ios-build.yml` on `macos-26`: `xcodebuild build-for-testing`/`test` for the Swift protocol package (works without a phone); `xcodebuild archive` with `CODE_SIGNING_ALLOWED=NO` → upload unsigned `.ipa` artifact.
- `windows-build.yml` on `windows-latest`: build + unit tests + package.
- You download the IPA artifact on Windows and sideload (Sideloadly/AltStore) or I wire signing once you decide on an Apple account type (secrets stored in GitHub Secrets, never in the repo).

## Rules I will follow
- Branch per milestone (`milestone-N-...`), meaningful commits, no force-push to `main`, no silent feature removal.
- `docs/STATUS.md` is updated every milestone: implemented / tested / untested / limitations / bugs.
- Anything needing purchase, paid service, private API or irreversible change → I stop and ask first.
