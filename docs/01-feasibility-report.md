# Milestone 1 — Technical Feasibility Report

Project: independent iPhone → Windows screen mirroring app (own code, own branding; not a copy of DouWan or any other product).
Date: 2026-12-21. Status of this document: **research only, nothing here has been tested on real hardware yet.**

Legend for "Verified": **Doc** = read in vendor/community documentation during this research. **Unverified** = plausible but must be proven on the real iPhone/PC before relying on it.

---

## 0. What I could and could not inspect

| Item | Result |
|---|---|
| Your repo `filmybro48-ship-it/screenshare-` | Inspected. Contains only a one-line `README.md`. Nothing to overwrite. |
| Your Windows PC (RAM, SSD, USB controllers, NICs, GPU driver) | **Cannot be inspected from this cloud workspace.** I have no link to your computer. Run `scripts/inspect-windows-env.ps1` and send me the output. Until then, the Ryzen 9 9900X3D / RTX 5070 are *your stated specs*, not verified. |
| Your iPhone 17 Pro Max / iOS 27.3 | Cannot be inspected. Stated spec only. |
| macOS build | Not available locally. Plan uses GitHub-hosted macOS runners (section 6). |

---

## 1. Key finding in one paragraph

A wired iPhone → Windows mirror **without a capture card is technically viable**, but not through any "USB video" API. iOS has no USB-debugging or USB-display mode for third-party apps. The viable design is: the iPhone app captures the screen with **ReplayKit (Broadcast Upload Extension)**, encodes with **VideoToolbox**, and sends the encoded stream over a **TCP connection tunnelled through USB by Apple's `usbmuxd` service** (shipped on Windows with Apple's device support software). The same stream protocol also runs over Wi-Fi/LAN. The USB tunnel relies on the usbmuxd protocol, which is **not a documented public Apple API for Windows** — it is widely used (libimobiledevice, PeerTalk, Duet Display) but carries distribution/maintenance risk that you should know about (section 3).

---

## 2. Feature classification (required by your brief)

| Feature | Class | Notes |
|---|---|---|
| iPhone screen capture (system-wide) | **Supported with limitations** | ReplayKit Broadcast Upload Extension, user must start via system picker each session; 50 MB extension memory cap; DRM/protected content is not captured. |
| H.264 / HEVC hardware encode on iPhone | **Fully supported** | VideoToolbox. |
| Wi-Fi/LAN streaming, discovery, pairing | **Fully supported** | Bonjour + Network.framework. |
| Wired USB-C transport, no capture card | **Supported with limitations / partly unverified** | Via usbmuxd TCP tunnel. Needs Apple device software on Windows. Must be physically tested incl. that an extension can accept the connection. |
| 4K capture | **Not possible as a true capture mode** | Capture resolution = the phone's panel resolution (see §4). Upscaling to "4K" would be fake. |
| 1080p / 1440p / 720p output | **Supported** | Downscale from native; real, selectable. |
| 60 FPS | **Supported with limitations** | Depends on content and thermal state. |
| 120 FPS | **Not possible through public APIs (as of current reports)** | See §4. Will be shown as "not available", never faked. |
| System audio | **Supported with limitations** | Only app audio ReplayKit provides (`audioApp`) and mic (`audioMic`). Protected audio not captured. |
| Windows hardware decode on RTX 5070 | **Supported** | Blackwell NVDEC / D3D11VA; see §5. |
| Windows recording (H.264/HEVC) | **Supported** | NVENC or re-mux of the received stream. |
| OBS source / virtual camera | **Supported, separate milestone** | `MFCreateVirtualCamera` (Windows 11); OBS window/game capture works earlier at zero cost. |
| Programmatic start of capture without user tap | **Not possible** | Apple requires explicit user action each broadcast. |
| Remote control of the iPhone from PC | **Out of scope / not possible publicly** | Not in your brief. |

---

## 3. USB investigation (priority #2 in your list)

### Options considered

| # | Option | Official? | Needs extra hardware/driver | Verdict |
|---|---|---|---|---|
| A | **usbmuxd TCP tunnel** (iPhone app listens on a TCP port; Windows connects through Apple's usbmuxd) | Protocol is not a documented Apple public API, but it is the mechanism iTunes/Finder use and is relied on by long-lived products | Apple device support on Windows (iTunes from apple.com, or whatever package provides the Apple Mobile Device Service) | **Recommended** |
| B | **USB tethering / Personal Hotspot over USB** (iPhone appears as a network adapter, then normal TCP) | User-facing iOS feature; officially supported | Apple driver on Windows | **Fallback.** Needs Personal Hotspot enabled; changes the phone's network behaviour. Also gives a plain IP link so the same LAN code works. |
| C | QuickTime-style wired screen capture (CoreMediaIO / AVFoundation device over USB) | Private/undocumented on the wire | Replacing Windows USB drivers (libusb/WinUSB) | **Rejected for now.** Private protocol, driver replacement, high breakage risk. Per your rules I will not use it without asking you first. |
| D | HDMI/USB capture card | Official | Extra hardware | **Excluded by you.** |
| E | "USB debugging"/ADB-style | Does not exist on iOS | — | **Not possible.** |

### Why option A is plausible
- `usbmuxd` multiplexes TCP connections over USB to a listening port on the device; on Windows its service comes with Apple's device software, and libusbmuxd/`iproxy` speak to it on `localhost:27015`. (libimobiledevice docs.)
- A host library can connect "to any listening localhost socket on the device" (libusbmuxd README).
- PeerTalk is built exactly on this and is cited as used by Duet Display (a shipping iPhone-as-display product) and Facebook Origami Live.

### Risks that must be tested on your hardware before USB is marked "done"
1. **Can a ReplayKit Broadcast Upload Extension host the listening socket and accept a usbmuxd-tunnelled connection while the phone is locked/another app is foreground?** *Unverified.* The main app cannot be relied on to stay alive in the background, so the listener must live in the extension.
2. **Which Windows package provides usbmuxd on a current Windows 11 build?** Sources say iTunes from apple.com provides it; Sideloadly's docs say the Microsoft Store iTunes does *not* work for their tool. Whether the Microsoft Store "Apple Devices" app exposes the same service is *unverified* — your PC will tell us.
3. **Throughput/latency of the tunnel.** USB-C on the iPhone 17 Pro Max may expose USB 3 speeds, but the usbmuxd path may be much slower than the cable. *Unverified* — measure it.
4. **Distribution risk:** the usbmuxd client protocol is reverse-engineered/community-documented. For a personal-use app this is acceptable; for public distribution it is a risk I will flag again before Milestone 5.

If A fails test (1), the fallback is B (USB tethering), which uses the same TCP protocol.

---

## 4. iPhone capture limits (ReplayKit)

| Topic | Finding | Source |
|---|---|---|
| Extension memory | Broadcast Upload Extensions have a hard ~**50 MB** cap; exceeding it kills the extension. Design: encode immediately with VideoToolbox, never keep more than 2–3 buffers, no big libraries in the extension. | Apple Developer Forums; Twilio ReplayKit docs; ZEGOCLOUD FAQ |
| Data delivered | Extension receives **raw, unencoded** sample buffers → we must encode ourselves. | Apple Platform Security guide |
| Capture scope | System-wide (incl. Home Screen) is possible via broadcast extension. | Twilio ReplayKit docs |
| User action | User must start from the system broadcast picker; cannot be started silently. Shows the red recording indicator. | Apple Security guide; Apple forums |
| Resolution | iOS 26 made normal screen recordings full-resolution (iPhone 16 Pro Max: 1320×2868, previously 884×1920). **Whether ReplayKit broadcast frames on iOS 27.3 deliver native resolution on your 17 Pro Max must be measured**, not assumed. | 9to5Mac (iOS 26 recording) — *Unverified for ReplayKit/iOS 27* |
| Frame rate | A developer report states ReplayKit broadcast upload extension frames cap at **exactly 60 fps**, even on 120 Hz ProMotion devices (a related ScreenCaptureKit-on-iPadOS-27 report says the same). → 120 FPS = **not available** via public API as currently reported. We will display the measured rate only. | Apple Developer Forums threads 848296 and tag page |
| Audio | `audioApp` and `audioMic` buffer types exist; no promised access to all system sounds or DRM audio. When nothing is playing, ReplayKit sends silence. | Apple ReplayKit docs |
| Protected content | ReplayKit is incompatible with DRM/FairPlay-protected content; will appear blank/blocked. We will not try to bypass this. | Apple ReplayKit docs / forums |
| Known iOS 26 issue | Reports of ReplayKit UI problems on iOS 26.x; iOS 27.3 behaviour must be tested. | Apple forums thread 801245 |

**Consequence for your capture-settings requirement:** the app will only show a resolution/FPS as *active* when the encoder is actually receiving it. "4K" and "120 FPS" will be shown as unavailable unless measurement proves otherwise.

---

## 5. Windows side

| Area | Recommendation | Why / limits |
|---|---|---|
| Language/UI | **C#/.NET 9+ with WinUI 3** for UI; **native C++ (or a thin C++/C# interop layer)** for decode + render pipeline. Alternative: WPF if WinUI 3 packaging causes friction. | UI never blocks on the media thread. |
| Decode | **FFmpeg (libavcodec) with `d3d11va`** hardware decode, output to a D3D11 texture; **NVDEC via Video Codec SDK** as an optional path. Software decode fallback always present. Show "HW decode: active/inactive" in the UI. | D3D11VA on an RTX 5070 uses NVDEC under the hood and keeps frames on GPU. The Video Codec SDK adds code/licensing weight; I will only adopt it if D3D11VA is measurably worse. |
| Render | Direct3D 11 swap chain (flip model, waitable, tearing allowed), shader for rotate/zoom/crop. | Avoids GPU→CPU copies. |
| Encode (recording) | **NVENC** (H.264/HEVC) from the decoded D3D11 texture, or **stream copy** of the received H.264/HEVC (zero re-encode, no quality loss) as the default. | Blackwell NVENC supports H.264, HEVC, AV1 (NVIDIA). |
| GPU facts (NVIDIA docs) | Blackwell adds 4:2:2 H.264/HEVC; Video Codec SDK 13.x current. | 4:2:2 is irrelevant for this pipeline — iPhone sends 4:2:0. |
| Audio | WASAPI shared-mode output; Opus or AAC-LC from phone; drift-compensated clock sync to video PTS. | — |
| Virtual camera | `MFCreateVirtualCamera` (Windows 11; only `SoftwareCameraSource` type is supported in current release). Requires a COM media source DLL. | Official Microsoft API. Milestone 8. |
| OBS | Step 1: capture the player window (Window Capture / Game Capture). Step 2: virtual camera. Step 3 (optional): OBS plugin. | Do the cheap thing first. |

"Does the RTX 5070 help?" — **yes for decode and for recording encode; no for network or iPhone-side latency.** Expected decode time for 1080p/1440p 60 fps is a small fraction of a frame; measure to confirm.

---

## 6. Building and installing the iPhone app without a local Mac

You develop on Windows 11. Xcode only runs on macOS. Plan:

| Task | Where | Status |
|---|---|---|
| Write Swift/SwiftUI source | Windows / this cloud workspace (text files) | Possible |
| Compile & run unit tests | **GitHub Actions macOS runner** (`macos-26`, Apple Silicon; Xcode 27 runner image is GA) | Possible. Billing/minutes for macOS runners not verified here — check your GitHub plan (your repos are public, which usually matters) |
| Run on iOS Simulator | GitHub Actions | Possible, but **ReplayKit broadcast capture is not meaningful in Simulator** → the capture path can only be tested on your real iPhone (*Unverified; assume true*). |
| Produce IPA | GitHub Actions `xcodebuild archive` with signing disabled (`CODE_SIGNING_ALLOWED=NO`) → unsigned `.ipa` artifact | Possible |
| **Sign + install on your iPhone** | **Needs an Apple ID.** Free Apple ID: apps expire after **7 days**, max 3 sideloaded apps at once, and tools like Sideloadly/AltStore on Windows need Apple's iTunes (not the Store version). A broadcast app has **two targets** (app + extension) and both need signing. Paid Developer Program (USD 99/yr) removes the 7-day limit and allows TestFlight. | Needs your decision — see below |
| Debug on device | Not possible from Windows without a Mac. We rely on on-screen logs, a log stream sent to the PC over the same connection, and CI-built diagnostic builds. | Limitation |

**Decision needed from you (I will not pay or sign up for anything):** free Apple ID + sideloading vs. paid Apple Developer account. I will build for the free path first, but extension entitlements (App Groups) may be restricted on free accounts — if that blocks us I will tell you before changing the design.

I will never say "IPA done" until a build is signed and **installed and launched on your phone**.

---

## 7. Competitor / reference landscape

What I could actually verify from public sources:

- **AirPlay-receiver style (AirServer, Reflector, LonelyScreen, many Store apps):** the PC pretends to be an AirPlay target; iPhone uses Control Center → Screen Mirroring. No iPhone app needed, Wi-Fi only. Not what you want as the architecture (no USB, limited control).
- **App-pair style (DouWan, ApowerMirror, LetsView, AirDroid Cast, iMyFone MirrorTo):** an app on both sides; marketed as supporting USB. Public articles say iPhones have no USB-debugging mode and that the PC software must be installed; **how each product moves frames over the cable is not publicly documented, and I did not reverse-engineer any of them.** The usbmuxd + ReplayKit design above is the standard public way and is consistent with their descriptions, but I cannot confirm their internals.
- **Duet Display** (iPhone as a Mac/PC display) publicly uses PeerTalk/usbmuxd — good precedent for option A.

I will not download or modify any of these products, as you requested.

---

## 8. Latency measurement method (no invented numbers)

- Every video packet carries `capture_pts` (phone monotonic clock, ns) and `send_time`.
- Windows computes **one-way estimate** with an NTP-style 4-timestamp clock-offset exchange (ping/pong over the same connection, keep the min-RTT sample). Accuracy ≈ ±(RTT/2 asymmetry), typically ~1–3 ms on LAN/USB.
- **True glass-to-glass latency** = display of change on the PC vs. change on the phone. Software can only estimate it (capture→present). For ground truth, use a **240 fps phone camera filming both screens with a running millisecond stopwatch** (accuracy ≈ ±4 ms). The report will say which number is estimated vs. measured.
- Stage timers: capture→encode-in, encode time, send, receive, decode time, present. Shown separately in the stats panel.

---

## 9. Security design summary

- Pairing: 6-digit code displayed on PC, entered on iPhone (or QR); derive keys with a PAKE-style handshake (SPAKE2/OPAKE-like) or at minimum ECDH + code-authenticated transcript, then store a long-term pinned key per device.
- Transport: TLS 1.3 PSK/pinned certs for TCP; for any UDP media path, AEAD (ChaCha20-Poly1305) per packet. USB tunnel uses the same encryption (it is not inherently private).
- No cloud, no telemetry, no analytics SDKs. Local-only logs.
- Input validation: strict length/type checks, max frame size, sequence/time sanity, fuzz tests on the packet parser.
- Recording indicator: iOS shows its own red indicator; Windows shows a visible "REC" indicator while saving.

---

## 10. Recommended architecture (summary; details in `02-architecture.md`)

- **Transport v1: TCP** (over Wi-Fi/LAN and over usbmuxd) with a custom framed protocol, because usbmuxd is TCP-only and TCP is reliable/ordered. Add **UDP/QUIC for Wi-Fi** later only if measurements show head-of-line blocking hurts latency under packet loss. Choice is made by measurement per your brief.
- Phone: ReplayKit → VideoToolbox (low-latency, no B-frames, real-time) → framed packets.
- PC: receive → jitter-minimal queue (1–2 frames) → D3D11VA decode → D3D11 render; parallel branch for recording.

## 11. Open questions for you

1. Run `scripts/inspect-windows-env.ps1` on your PC and send me the output.
2. Free Apple ID sideloading, or paid Apple Developer account? (I won't buy anything.)
3. Is iTunes (from apple.com) or the Microsoft Store "Apple Devices" app installed on your PC? The script reports it.
4. Do you want the repo `duwan-screenshare` (also on your account) to be ignored? I only touched `screenshare-`.

## 12. Sources

- Apple ReplayKit: https://developer.apple.com/documentation/replaykit
- RPBroadcastSampleHandler: https://developer.apple.com/documentation/replaykit/rpbroadcastsamplehandler
- RPSampleBufferType: https://developer.apple.com/documentation/replaykit/rpsamplebuffertype
- ReplayKit security: https://support.apple.com/guide/security/seca5fc039dd/web
- 50 MB extension limit: https://developer.apple.com/forums/thread/127985 · https://www.zegocloud.com/docs/faq/ios-screen-sharing-crash · https://github.com/twilio/video-quickstart-ios/blob/master/ReplayKitExample
- ReplayKit 60 fps cap report: https://developer.apple.com/forums/thread/848296
- iOS 26 full-res recordings: https://9to5mac.com/2025/09/05/ios-26-adds-higher-quality-screen-recordings-iphone-ipad/
- usbmuxd / libusbmuxd: https://github.com/libimobiledevice/libusbmuxd · https://cgit.libimobiledevice.org/usbmuxd.git/plain/README?h=lograw
- PeerTalk: https://github.com/rsms/peertalk
- NVIDIA Video Codec SDK: https://developer.nvidia.com/video-codec-sdk
- MFCreateVirtualCamera: https://learn.microsoft.com/windows/win32/api/mfvirtualcamera/nf-mfvirtualcamera-mfcreatevirtualcamera
- GitHub macOS runners: https://github.blog/changelog/2026-02-26-macos-26-is-now-generally-available-for-github-hosted-runners/ · https://github.blog/changelog/2026-10-16-xcode-27-runner-image-generally-available/
- Unsigned CI archive: https://developer.apple.com/forums/thread/756119
- Sideloading limits: https://sideloadly.io/faq
