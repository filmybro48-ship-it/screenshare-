# Streaming protocol — DRAFT v0 (to be finalised in Milestone 2/3)

All integers big-endian. One byte-stream (TCP) carrying length-prefixed frames. Same framing over Wi-Fi and over the usbmuxd USB tunnel.

## Frame header (16 bytes)
| Offset | Size | Field |
|---|---|---|
| 0 | 2 | magic `0x5353` ("SS") |
| 2 | 1 | version (=1) |
| 3 | 1 | type (see below) |
| 4 | 4 | payload length (max 16 MiB; reject larger) |
| 8 | 4 | sequence number (per type) |
| 12 | 4 | flags |

## Types
| Type | Name | Payload |
|---|---|---|
| 0x01 | HELLO | protocol versions, device name, device id, capabilities (codecs, max res/fps, audio) |
| 0x02 | HELLO_ACK | chosen version/codec/resolution/fps/bitrate |
| 0x03 | AUTH | pairing proof / session key confirmation |
| 0x10 | VIDEO_CONFIG | codec (H264=1, HEVC=2), width, height, fps, orientation, parameter sets (SPS/PPS/VPS) |
| 0x11 | VIDEO_FRAME | u64 capture_pts_ns, u64 send_time_ns, u8 keyframe, NAL data (Annex B or AVCC — fixed in v1) |
| 0x20 | AUDIO_CONFIG | codec, sample rate, channels, source (app / mic) |
| 0x21 | AUDIO_FRAME | u64 pts_ns, data |
| 0x30 | PING / 0x31 PONG | t1,t2,t3 for NTP-style clock offset |
| 0x40 | STATS | phone-side encode ms, dropped frames, thermal state, battery |
| 0x50 | REQUEST_KEYFRAME | — |
| 0x51 | SET_QUALITY | target bitrate, fps, resolution (Windows → phone) |
| 0x52 | ORIENTATION | rotation change, new dimensions |
| 0x7F | ERROR / BYE | code, message |

## Handshake
1. Transport connects (LAN via Bonjour `_screenshare._tcp`, or USB via usbmuxd to fixed phone port).
2. HELLO ↔ HELLO_ACK negotiate version/codec/res/fps (only values the phone reports as achievable).
3. AUTH: first time → 6-digit code pairing; later → pinned key mutual auth.
4. VIDEO_CONFIG, then frames. Receiver may send REQUEST_KEYFRAME/SET_QUALITY.

## Error handling / reconnection
- Parser rejects: bad magic, unknown version, length > cap, non-monotonic sequence jumps beyond window, truncated payloads.
- On disconnect: phone keeps capturing 10 s (extension alive) and retries; PC shows "Reconnecting…"; after reconnect a keyframe is forced.
- Backpressure: if send queue > 2 frames, drop non-key frames and report `dropped`.
