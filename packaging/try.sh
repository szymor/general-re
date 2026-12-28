#!/bin/bash
# Unpacks a package into a folder with a Russian name, starts the game and takes a picture of the
# screen. Fails if the game does not stay open. Usage: try.sh PACKAGE PICTURE
set -euo pipefail
package=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
picture=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
folder=$(mktemp -d)/Игра
mkdir -p "$folder"
cd "$folder"
export SDL_AUDIO_DRIVER=dummy
case $package in *.zip) unzip -q "$package" ;; *) tar -xzf "$package" --strip-components=1 ;; esac
find . -type f | sort | head -60
if [ "$(uname)" = Darwin ]; then
  app=$(find . -name '*.app' -maxdepth 2)
  codesign --verify --deep --strict "$app"
  program="$app/Contents/MacOS/General"
  lipo -info "$program"
  otool -L "$program" | grep -v '/System/\|/usr/lib/\|:$' && { echo "needs libraries that other computers do not have"; exit 1; }
  photograph() { screencapture -x "$picture"; }
else
  export HOME=$folder/home XDG_DATA_HOME=$folder/home DISPLAY=:93
  unset WAYLAND_DISPLAY
  mkdir "$HOME"
  Xvfb :93 -screen 0 1100x800x24 >/dev/null 2>&1 &
  trap 'kill %1' EXIT
  sleep 2
  program=./general
  if ldd "$program" | grep 'not found\|ssl\|crypto\|SDL\|wx_\|lua'; then echo "needs libraries that other computers do not have"; exit 1; fi
  photograph() { import -window root "$picture"; }
fi
"$program" & game=$!
sleep 8
photograph || echo "no picture could be taken"
kill -0 $game || { echo "the game has closed"; exit 1; }
kill $game
echo "The game runs."
