W=$(cd "$(dirname "$0")" && pwd); bash $W/sims.sh $1; cd ~/b9-$1
for e in ~/sims/$1/*; do n=$(basename $e); mkdir -p .pio/build/$n; cp $e .pio/build/$n/program; done
R=4 bash $W/smoke.sh $1
