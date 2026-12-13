#!/bin/sh
# Turns the ElevenLabs MP3s in sounds/src/ (siren_wail.mp3, vo_pursuit.mp3, ...) into the game's own
# format: sounds/<name>.raw, 16-bit mono at 22050 Hz. Needs ffmpeg. The build runs this for you.
# Any sound without an MP3 is made in code by the game instead.
cd "$(dirname "$0")/.." || exit 1
n=0
for f in sounds/src/*.mp3 sounds/src/*.wav; do
  [ -e "$f" ] || continue
  name=$(basename "$f"); name=${name%.*}
  ffmpeg -loglevel error -y -i "$f" -ac 1 -ar 22050 -f s16le "sounds/$name.raw" && n=$((n + 1))
done
echo "convert_sounds: $n sound files ready in sounds/"
