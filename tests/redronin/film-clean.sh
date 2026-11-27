#!/bin/sh
# film-clean.sh FILM X Y W H -- the seal must be on the screen, not in the
# film: counts the vermilion pixels (the 録 seal's ground, #B5121B) in the
# box X,Y WxH (in the film's own pixels) of FILM's last frame. Passes with
# fewer than 40 of them (a stray red pixel or two of a window is allowed).
set -u
film=$1 x=$2 y=$3 w=$4 h=$5
n=$(ffmpeg -loglevel error -sseof -0.4 -i "$film" -frames:v 1 \
	-vf "crop=$w:$h:$x:$y,format=rgb24" -f rawvideo - \
	| od -An -v -tu1 -w3 \
	| awk '$1 > 140 && $2 < 70 && $3 < 70 { n++ } END { print n + 0 }')
echo "$n vermilion pixels where the seal is, in the film's last frame"
[ "$n" -lt 40 ]
