#!/usr/bin/env bash
# Builds the AIVERSE version of the game for the browser and stages it for static hosting.
#   tools/aiverse/build-web.sh [out dir]        (default: build/aiverse-site)
# Needs an active Emscripten SDK of the version in $AIVERSE_ROOT/platform/web/emscripten-version.txt (source emsdk_env.sh).
# AIVERSE_ROOT defaults to the pinned submodule third_party/aiverse; BUILD_ROOT to build/.
set -euo pipefail
here="$(cd "$(dirname "$0")/../.." && pwd)"
engine="${AIVERSE_ROOT:-$here/third_party/aiverse}"
build="${BUILD_ROOT:-$here/build}/aiverse-web"
site="${1:-${BUILD_ROOT:-$here/build}/aiverse-site}"
[ -f "$engine/CMakeLists.txt" ] || { echo "engine missing: git submodule update --init --depth 1 third_party/aiverse" >&2; exit 1; }
command -v emcc >/dev/null || { echo "emcc not found: activate the Emscripten SDK $(cat "$engine/platform/web/emscripten-version.txt")" >&2; exit 1; }
[ -n "${EMSDK:-}" ] || { echo "EMSDK is not set: source emsdk_env.sh" >&2; exit 1; }

node "$here/tools/aiverse/make_map.mjs"
python3 "$here/tools/aiverse/make_models.py" >/dev/null

cmake -S "$engine" --preset web -B "$build" \
  -DAIVERSE_CONTENT_DIR="$here/taiga" -DAIVERSE_FETCH_TEMPLATES=OFF \
  -DAIVERSE_BUILD_TESTS=OFF -DAIVERSE_BUILD_TOOLS=OFF -DAIVERSE_BUILD_STUDIO_HTML5=OFF \
  -DCMAKE_EXE_LINKER_FLAGS="-sSTACK_SIZE=1MB ${AIVERSE_WEB_LINK_EXTRA:-}"   # the default 64 KB wasm stack overflows in prepareGpuModelDraws under -sASSERTIONS; CI adds --profiling-funcs
cmake --build "$build" --target aiverse_client
cp "$here/tools/aiverse/favicon.ico" "$build/favicon.ico"   # browsers request it; a 404 fails the smoke test
python3 "$engine/tools/web/stage_static.py" "$build" "$site"
# Game-side web plugin (old three.js save import): copy it next to index.html and load it at the engine's marker,
# in the build directory (smoke test, CI) and in the staged site alike.
for dir in "$build" "$site"; do
mkdir -p "$dir/plugins"
cp "$here/tools/aiverse/web/taiga-legacy.js" "$dir/plugins/"
python3 - "$dir/index.html" <<'PY'
import re, sys
p = sys.argv[1]
html = open(p, encoding="utf-8").read()
tag = '<script src="plugins/taiga-legacy.js"></script>'
if tag not in html:
    html, n = re.subn(r'(<meta[^>]*aiverse-plugin-scripts[^>]*>)', lambda m: m.group(1) + tag, html, count=1)
    if n != 1: sys.exit("index.html has no aiverse-plugin-scripts marker")
    open(p, "w", encoding="utf-8").write(html)
PY
done
echo "staged: $site  (test: python3 $engine/tools/web/serve.py $site --no-isolation)"
