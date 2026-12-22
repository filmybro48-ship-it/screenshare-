#!/usr/bin/env bash
# Creates synthetic Annex-B test streams (ffmpeg testsrc2 has a burned-in frame counter + clock).
# Usage: make_test_streams.sh OUTDIR [seconds] [WxH] [fps]
set -euo pipefail
out=${1:?outdir}; secs=${2:-3}; size=${3:-1280x720}; fps=${4:-60}
mkdir -p "$out"
src="testsrc2=size=${size}:rate=${fps}"
ffmpeg -v error -y -f lavfi -i "$src" -t "$secs" -c:v libx264 -preset ultrafast -tune zerolatency -bf 0 \
  -x264-params "aud=1:keyint=30:repeat-headers=1" -pix_fmt yuv420p -f h264 "$out/test.h264"
ffmpeg -v error -y -f lavfi -i "$src" -t "$secs" -c:v libx265 -preset ultrafast -tune zerolatency \
  -x265-params "aud=1:keyint=30:bframes=0:repeat-headers=1:log-level=error" -pix_fmt yuv420p -f hevc "$out/test.hevc"
ls -l "$out"
