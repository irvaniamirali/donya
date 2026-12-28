#!/bin/sh
set -eu

destination="$(dirname "$0")/fixtures"
mkdir -p "$destination"

ffmpeg -nostdin -y -hide_banner -loglevel error \
    -f lavfi -i 'color=c=0x345678:s=64x64:d=0.1' \
    -frames:v 1 "$destination/cover.png"

for format in flac mp3 wav aac alac vorbis; do
    case "$format" in
        flac) output="$destination/metadata-flac.flac"; audio_encoder=flac; container=flac ;;
        mp3) output="$destination/metadata-mp3.mp3"; audio_encoder=libmp3lame; container=mp3 ;;
        wav) output="$destination/metadata-wav.wav"; audio_encoder=pcm_s16le; container=wav ;;
        aac) output="$destination/metadata-aac.m4a"; audio_encoder=aac; container=ipod ;;
        alac) output="$destination/metadata-alac.m4a"; audio_encoder=alac; container=ipod ;;
        vorbis) output="$destination/metadata-vorbis.ogg"; audio_encoder=vorbis; container=ogg ;;
    esac

    if [ "$format" = vorbis ]; then
        ffmpeg -nostdin -y -hide_banner -loglevel error \
            -f lavfi -i 'sine=frequency=613:sample_rate=44100:duration=0.4' \
            -map_metadata -1 -ac 2 -c:a "$audio_encoder" -strict -2 -q:a 3 \
            -metadata title='آزمون موسیقی' \
            -metadata artist='Primary Artist' \
            -metadata album='Synthetic Metadata Album' \
            -metadata album_artist='Album Artist' \
            -metadata genre='Synthetic Genre' \
            -metadata comment='Generated Donya metadata fixture' \
            -metadata date='2024-09-10' \
            -metadata track='3/12' \
            -metadata disc='2/2' \
            -f "$container" "$output"
    elif [ "$format" = wav ]; then
        ffmpeg -nostdin -y -hide_banner -loglevel error \
            -f lavfi -i 'sine=frequency=613:sample_rate=44100:duration=0.4' \
            -map_metadata -1 -ac 2 -c:a "$audio_encoder" \
            -metadata title='آزمون موسیقی' \
            -metadata artist='Primary Artist' \
            -metadata album='Synthetic Metadata Album' \
            -metadata album_artist='Album Artist' \
            -metadata genre='Synthetic Genre' \
            -metadata comment='Generated Donya metadata fixture' \
            -metadata date='2024-09-10' \
            -metadata track='3/12' \
            -metadata disc='2/2' \
            -f "$container" "$output"
    else
        ffmpeg -nostdin -y -hide_banner -loglevel error \
            -f lavfi -i 'sine=frequency=613:sample_rate=44100:duration=0.4' \
            -i "$destination/cover.png" \
            -map 0:a -map 1:v -map_metadata -1 -ac 2 \
            -c:a "$audio_encoder" -c:v copy -disposition:v attached_pic \
            -metadata:s:v title='Generated cover' \
            -metadata:s:v comment='Cover (front)' \
            -metadata title='آزمون موسیقی' \
            -metadata artist='Primary Artist' \
            -metadata album='Synthetic Metadata Album' \
            -metadata album_artist='Album Artist' \
            -metadata genre='Synthetic Genre' \
            -metadata comment='Generated Donya metadata fixture' \
            -metadata date='2024-09-10' \
            -metadata track='3/12' \
            -metadata disc='2/2' \
            -f "$container" "$output"
    fi
done
