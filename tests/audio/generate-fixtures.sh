#!/bin/sh
set -eu

destination="$(dirname "$0")/fixtures"
mkdir -p "$destination"

ffmpeg -nostdin -y -hide_banner -loglevel error \
    -f lavfi -i 'sine=frequency=997:sample_rate=44100:duration=0.25' \
    -ac 2 -map_metadata -1 -c:a pcm_s16le "$destination/sample.wav"
ffmpeg -nostdin -y -hide_banner -loglevel error \
    -f lavfi -i 'sine=frequency=997:sample_rate=44100:duration=0.25' \
    -ac 2 -map_metadata -1 -c:a flac "$destination/sample.flac"
ffmpeg -nostdin -y -hide_banner -loglevel error \
    -f lavfi -i 'sine=frequency=997:sample_rate=44100:duration=0.25' \
    -ac 2 -map_metadata -1 -c:a libmp3lame -b:a 96k "$destination/sample.mp3"
ffmpeg -nostdin -y -hide_banner -loglevel error \
    -f lavfi -i 'sine=frequency=997:sample_rate=44100:duration=0.25' \
    -ac 2 -map_metadata -1 -c:a aac -b:a 96k "$destination/sample-aac.m4a"
ffmpeg -nostdin -y -hide_banner -loglevel error \
    -f lavfi -i 'sine=frequency=997:sample_rate=44100:duration=0.25' \
    -ac 2 -map_metadata -1 -c:a alac "$destination/sample-alac.m4a"
ffmpeg -nostdin -y -hide_banner -loglevel error \
    -f lavfi -i 'sine=frequency=997:sample_rate=44100:duration=0.25' \
    -ac 2 -map_metadata -1 -c:a vorbis -strict -2 -q:a 3 "$destination/sample.ogg"
