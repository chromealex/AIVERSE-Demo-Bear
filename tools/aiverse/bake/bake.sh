#!/usr/bin/env bash
# Bakes the art of the original three.js version into AIVERSE glTF models with its own textures.
#   tools/aiverse/bake/bake.sh
# The three.js sources are read from git (commit 4f903fe, the last three.js version, docs/), so a full clone is needed.
# Writes taiga/models/bear.glb, taiga/models/forest/*.glb and taiga/models/forest/textures/*; the output is committed, the build does not run this.
set -euo pipefail
here="$(cd "$(dirname "$0")/../../.." && pwd)"
ref=4f903fe
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
git -C "$here" cat-file -e "$ref^{commit}" 2>/dev/null || { echo "commit $ref missing: run git fetch --unshallow" >&2; exit 1; }
mkdir -p "$tmp/src"
git -C "$here" archive "$ref" docs | tar -x -C "$tmp/src" --strip-components=1
# expose the generator functions of forest.js (module-private in the game)
printf '\nexport {Batch,vegetation,spruce,crown,tapered,spray,boulder,fan,bilberry,cushion,sedge,litter}\n' >> "$tmp/src/forest.js"
# the bear (bear.js): expose its builders; lighter lofts and solids than the game's close-up (a web budget)
printf '\nexport {torso,face,leg,bodyData,furData,elements,headParts,mandible,legs,bones,walk}\n' >> "$tmp/src/bear.js"
sed -i "s/?112:36/?40:20/; s/?80:24/?28:12/; s/'body',5,96/'body',3,64/; s/'leg',4,48/'leg',3,32/; s/'ear',4,48/'ear',3,24/; s/'jaw',4,40/'jaw',3,24/" "$tmp/src/bear.js"
BEAR_FUR_KEEP=64 node "$here/tools/aiverse/bake/bake_bear.mjs" "$tmp/src" "$tmp/bear.json"
python3 "$here/tools/aiverse/bake/write_bear.py" "$tmp/bear.json" "$here/taiga/models/bear.glb"
out="$here/taiga/models/forest"
mkdir -p "$out"
node "$here/tools/aiverse/bake/bake.mjs" "$tmp/src" "$tmp/proto.json"
python3 "$here/tools/aiverse/bake/make_textures.py" "$tmp/src" "$out/textures"
python3 "$here/tools/aiverse/bake/write_glb.py" "$tmp/proto.json" "$out"
