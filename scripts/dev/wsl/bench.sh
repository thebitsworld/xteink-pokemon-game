# bench.sh <name> [commit]: what drawing a text page costs on the X3 / X4 (scripts/dev/draw_bench), with a commit also
# before the change, and whether the same pixels come out. Card fonts to draw too: ~/bench-fonts/*.cpfont
shopt -s nullglob; export FONTS=$(echo ~/bench-fonts/*.cpfont); O=~/bench-$1
[ -n "$2" ] && { echo "######## $2"; BASE=$2 bash scripts/dev/draw_bench/run.sh $O/before 2>&1; }
echo "######## now"; bash scripts/dev/draw_bench/run.sh $O/after 2>&1
[ -n "$2" ] && { diff $O/before/pixels.txt $O/after/pixels.txt && echo "pixels: the same as $2"; }
