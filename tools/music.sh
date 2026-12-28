#!/bin/sh
# Records the original's MIDI files as OGG Vorbis into assets/music.
# Usage: tools/music.sh FOLDER_WITH_MIDI_FILES GeneralUser-GS.sf2
# Needs fluidsynth and ffmpeg.
set -e
midi=$1
sounds=$2
out="$(dirname "$0")/../assets/music"
work=$(mktemp -d)
trap 'rm -r "$work"' EXIT
for i in 1 2 3 4 5 6 7; do
  fluidsynth -ni -g 0.5 -r 44100 -O float -T wav -F "$work/$i.wav" "$sounds" "$midi/$i.mid" >/dev/null
  # Every track gets the same loudness, without changing the balance within it, except for
  # single peaks that would be too loud. Silence at both ends is cut.
  trim="silenceremove=start_periods=1:start_threshold=-60dB,areverse,silenceremove=start_periods=1:start_threshold=-60dB,areverse"
  gain=$(ffmpeg -nostats -i "$work/$i.wav" -af "$trim,ebur128" -f null - 2>&1 | awk '/Summary/ {s = 1} s && $1 == "I:" {print -18 - $2}')
  ffmpeg -v error -y -i "$work/$i.wav" -af "$trim,volume=${gain}dB,alimiter=limit=0.84:level=false,apad=pad_dur=1" -c:a libvorbis -q:a 4 -map_metadata -1 -fflags +bitexact -flags:a +bitexact "$out/$i.ogg"
done
