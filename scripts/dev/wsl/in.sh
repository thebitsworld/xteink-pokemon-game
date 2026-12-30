# Called by run.sh, inside WSL.
. "$(dirname "$0")/env.sh"; N=$1; T=$WIN_HOME/wsl/sync-$N; D=~/b9-$N; M=$(cat $T/main)
[ -d $D ] || git clone -q --no-checkout $M $D
cd $D; git fetch -q origin; H=$(cat $T/head)
S=$(mktemp -d); tar xf $T/changed.tar -C $S
# restore only what an earlier sync changed, so unchanged files keep their times and need no rebuild
git checkout -q --detach $H 2>/dev/null || { git stash -qu; git checkout -q -f --detach $H; }
{ git diff --name-only; git ls-files -o --exclude-standard; } | sort > /tmp/had-$N; sort $T/files > /tmp/now-$N
comm -23 /tmp/had-$N /tmp/now-$N | while read -r f; do git checkout -q -- "$f" 2>/dev/null || rm -f "$f"; done
while read -r f; do tr -d '\r' < "$S/$f" > "$S/.lf"; cmp -s "$S/.lf" "$f" || { mkdir -p "$(dirname "$f")"; cat "$S/.lf" > "$f"; }; done < $T/files
xargs -r rm -f < $T/deleted; rm -rf $S
echo "[$N] $(git log --oneline -1) + $(git status --porcelain | wc -l) edited"
mapfile -t A < $T/args; exec bash "$(dirname "$0")/${A[0]}" $N "${A[@]:1}"
