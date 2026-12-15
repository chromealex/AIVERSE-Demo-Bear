#!/usr/bin/env bash
# Parity check of the C++ bear controller (taiga/native/core/Bear.cpp) against tools/aiverse/reference/world.js: the same scripted
# input (script.mjs) drives both for 2 minutes per seed; positions must agree to 1e-3 m on every frame, and a run
# that saves and loads the controller and the world edits every 37 frames must equal the uninterrupted one.
# At a knife edge of a turn (libm vs V8 last-bit rounding) the C++ bear may turn a few frames earlier or later
# while the positions stay equal: each such stretch must be at most 30 frames, at most 0.35 rad off, and end with
# the yaws equal again; at most 60 such frames per run. Anything else fails. Usage: tests/aiverse/check-controller.sh [seeds]
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; root="$here/../.."
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
g++ -std=c++20 -O2 -o "$tmp/bear" "$here/bear_cpp.cpp" "$root/taiga/native/core/Bear.cpp" "$root/taiga/native/core/World.cpp"
fail=0
for s in ${1:-1 2 3 4 5 6 7 8}; do
  SEED=$s ${NODE:-node} "$here/bear_js.mjs" 7200 > "$tmp/js.txt"
  SEED=$s "$tmp/bear" 7200 > "$tmp/cpp.txt"
  # saves: saving and loading every 37 frames (mid-climb, mid-fall included) must not change a single digit
  SEED=$s RESTORE_EVERY=37 "$tmp/bear" 7200 > "$tmp/restored.txt"
  cmp -s "$tmp/cpp.txt" "$tmp/restored.txt" || { echo "seed $s: save / load changes the run"; fail=1; }
  python3 - "$tmp/js.txt" "$tmp/cpp.txt" "$s" <<'PY' || fail=1
import sys
a=[l.split() for l in open(sys.argv[1])]; b=[l.split() for l in open(sys.argv[2])]
assert len(a)==len(b)
pos=max(max(abs(float(x[k])-float(y[k])) for k in (0,1,2)) for x,y in zip(a,b))
ya=[float(x[3]) for x in a]; yb=[float(y[3]) for y in b]
runs=[]; i=0
while i<len(ya):
    if abs(ya[i]-yb[i])>1e-3:
        j=i
        while j<len(ya) and abs(ya[j]-yb[j])>1e-3: j+=1
        runs.append((i,j,max(abs(ya[k]-yb[k]) for k in range(i,j)))); i=j
    else: i+=1
yawBad=sum(j-i for i,j,_ in runs)
yawWrong=[r for r in runs if r[1]-r[0]>30 or r[1]==len(ya) or r[2]>0.35]
for r in runs: print(f"  yaw differs on frames {r[0]}..{r[1]-1}, max {r[2]:.3f} rad")
events=a[-1][6:]==b[-1][6:]
climbs=sorted(set(l[5] for l in a))
print(f"seed {sys.argv[3]}: max position diff {pos:.2g} m, frames with other yaw {yawBad} in {len(runs)} turn(s), not converging {len(yawWrong)}, climbs {climbs}, hits/snaps {a[-1][6:]} vs {b[-1][6:]}")
sys.exit(0 if pos<1e-3 and yawBad<=60 and not yawWrong and events else 1)
PY
done
exit $fail
