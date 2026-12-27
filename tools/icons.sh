#!/bin/sh
# Draws the button icons from the SVG files in assets/icons. Needs rsvg-convert (librsvg).
set -e
cd "$(dirname "$0")/../assets/icons"
draw() { rsvg-convert -w 128 -h 128 "$1/$2.svg" -o "icon_$3.png"; }
draw tango Go-next next
draw tango Go-previous back
draw tango Computer computer
draw tango Help-browser help
draw tango Process-stop exit
draw tango Media-floppy save
draw tango Preferences-system options
draw tango Applications-internet globe
draw tango Document-new new
draw tango Folder-open folder
draw tango X-office-spreadsheet table
draw tango System-users people
draw tango Edit-clear clear
draw tango Utilities-system-monitor graph
draw tango View-refresh refresh
draw tango Emblem-important warning
draw noto emoji_u1f60e delighted
draw noto emoji_u1f642 pleased
draw noto emoji_u1f622 sad
draw noto emoji_u1f620 angry
draw noto emoji_u1f629 crushed
draw game mountains landscape
draw game position-marker territory
draw game exit-door door
draw game help question
draw game flying-flag flag
draw game trash-can bin
draw game histogram chart
draw game camping-tent tent
draw game black-knight-helm helmet
