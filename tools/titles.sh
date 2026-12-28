#!/bin/sh
# Draws the game's title for every language into assets/title_<language>.png; needs ImageMagick 7.
# All pictures have the same height and letter size. After adding a language here, name its
# picture in client/lang/text_<language>.lang (title.picture) and in client/CMakeLists.txt.
set -e
cd "$(dirname "$0")/../assets"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

draw() {  # language, title
  # White letters on black, with room for the outline and the shadow.
  magick -background black -fill white -font fonts/YesevaOne-Regular.ttf -pointsize 260 label:"$2" \
    -bordercolor black -border 24 -colorspace gray "$work/letters.png"
  size=$(magick identify -format '%wx%h' "$work/letters.png")
  half=$(magick identify -format '%[fx:ceil(w/2)]' "$work/letters.png")
  height=${size#*x}
  magick "$work/letters.png" -morphology Dilate Disk:4 "$work/outline.png"
  # From red to yellow, as in the original.
  magick \( -size "${height}x$half" gradient:'#f2932f-#e8532c' -rotate 90 \) \
    \( -size "${height}x$half" gradient:'#ffe04a-#f2932f' -rotate 90 \) +append +repage \
    -crop "$size+0+0" +repage "$work/letters.png" -alpha off -compose CopyOpacity -composite "$work/front.png"
  magick -size "$size" xc:'#140e0a' "$work/outline.png" -alpha off -compose CopyOpacity -composite "$work/back.png"
  magick "$work/back.png" -channel A -blur 0x5 -evaluate multiply 0.85 +channel "$work/shadow.png"
  magick -size "$size" xc:none "$work/shadow.png" -geometry +8+10 -compose Over -composite \
    "$work/back.png" -geometry +0+0 -composite "$work/front.png" -composite -depth 8 -strip "title_$1.png"
}

draw cs 'Generál'
draw en 'General'
draw fr 'Général'
draw it 'Generale'
draw pl 'Generał'
draw ru 'Генерал'
