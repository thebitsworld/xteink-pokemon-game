#!/bin/bash
# Mean life income of VanQuyenPace --economy over many seeds (single runs are chaotic: use 40).
#
# usage: scripts/vanquyen_pace_avg.sh [seeds]   (default 40; build test/build's VanQuyenPace first)
# Prints, for the 30, 60 and 120 minute readers: linh thạch earned a day, held at the end, days a life.
# Passes the environment on: VQ_BI_TICH_MASK=<bits> limits the bí tịch learned (0 = none),
# VQ_NO_SEASON=1 turns off tiết khí and lễ.
cd "$(dirname "$0")/../test/build" || exit 1
for seed in $(seq 1 "${1:-40}"); do
  VQ_SEED=$seed ./vanquyen_game/VanQuyenPace --economy | grep "Whole life" | head -3
done | awk '
  { split($0, a, " a day"); n = split(a[1], w, " "); perDay = w[n]; split($0, b, "held at the end "); held = b[2] + 0;
    split($0, c, "in "); split(c[2], d, " days"); days = d[1] + 0;
    k = (NR - 1) % 3; s[k] += perDay; h[k] += held; dd[k] += days; c2[k]++ }
  END { split("30 60 120", lab, " ");
        for (k = 0; k < 3; k++) printf "%smin: %.0f/day, held %.0f, %.0f days\n", lab[k+1], s[k]/c2[k], h[k]/c2[k], dd[k]/c2[k] }'
