# Status (updated: 2026-12-21, end of Milestone 1)

## Implemented
- Documentation only: feasibility report, architecture, protocol draft, roadmap, PC inspection script.

## Tested
- Nothing has been tested on hardware. No code exists yet.

## Untested / unverified assumptions (must be proven)
- Broadcast extension can host a TCP listener reachable through usbmuxd.
- Which Windows package provides usbmuxd on your PC.
- Native capture resolution and real max FPS on iPhone 17 Pro Max / iOS 27.3.
- USB tunnel throughput and latency.
- Free-Apple-ID signing works for app + broadcast extension.
- ReplayKit capture unusable in iOS Simulator (assumed).

## Known limitations (from research)
- 50 MB extension memory cap; user must start broadcast manually; DRM content not captured; 120 FPS reported unavailable; 4K only if panel is 4K (it isn't — upscaling will not be offered as "capture").

## Outstanding bugs
- None (no code).
