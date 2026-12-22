#!/usr/bin/env bash
# End-to-end loopback test: ss_gen (fake sender) -> real TCP -> ss_recv. Verifies bit-exact delivery,
# pacing and that the received stream decodes with ffmpeg. Usage: run_loopback.sh BUILD_DIR WORK_DIR
set -uo pipefail
B=${1:?build dir}; W=${2:?work dir}; fail=0
bash "$(dirname "$0")/make_test_streams.sh" "$W" 3 1280x720 60 >/dev/null
for codec in h264 hevc; do
  src="$W/test.$codec"; got="$W/recv.$codec"; port=$((24000 + RANDOM % 1000))
  # mode 1: receiver listens, sender connects (LAN-style)
  "$B/ss_recv" --listen $port --out "$got" > "$W/recv_$codec.txt" 2> "$W/recv_$codec.err" &
  rp=$!; sleep 0.3
  "$B/ss_gen" --file "$src" --codec $codec --width 1280 --height 720 --fps 60 --connect 127.0.0.1:$port 2> "$W/gen_$codec.err"
  wait $rp; rc=$?
  echo "--- $codec (receiver listens) rc=$rc"; cat "$W/recv_$codec.txt"; tail -1 "$W/gen_$codec.err"
  if [ $rc -ne 0 ]; then echo "FAIL: receiver rc"; fail=1; fi
  if cmp -s "$src" "$got"; then echo "PASS: received stream is byte-identical to source"; else echo "FAIL: byte mismatch"; fail=1; fi
  n=$(ffprobe -v error -count_frames -select_streams v:0 -show_entries stream=nb_read_frames -of csv=p=0 "$got" 2>/dev/null)
  echo "ffprobe decodable frames: $n (expected 180)"; [ "$n" = "180" ] || fail=1
  # mode 2: sender listens (USB/usbmuxd-style: phone listens, PC connects)
  port=$((25000 + RANDOM % 1000))
  "$B/ss_gen" --file "$src" --codec $codec --width 1280 --height 720 --fps 60 --listen $port 2> "$W/gen2_$codec.err" &
  gp=$!; sleep 0.3
  "$B/ss_recv" --connect 127.0.0.1:$port --out "$W/recv2.$codec" > "$W/recv2_$codec.txt" 2>/dev/null; rc=$?
  wait $gp
  echo "--- $codec (sender listens) rc=$rc"; grep -E 'result_ok|frames=' "$W/recv2_$codec.txt"
  cmp -s "$src" "$W/recv2.$codec" && echo "PASS: byte-identical" || { echo "FAIL: byte mismatch"; fail=1; }
  [ $rc -eq 0 ] || fail=1
done
exit $fail
