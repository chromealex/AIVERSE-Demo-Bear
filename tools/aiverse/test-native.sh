#!/usr/bin/env bash
# Builds and runs the policy tests of the native modules (no engine build needed: header policies + a few engine
# sources). Engine: third_party/aiverse or $AIVERSE_ROOT. Usage: tools/aiverse/test-native.sh
set -euo pipefail
here="$(cd "$(dirname "$0")/../.." && pwd)"
engine="${AIVERSE_ROOT:-$here/third_party/aiverse}"
out="$here/build/native-tests"
mkdir -p "$out"
srcs=(engine/core/Fixed.cpp engine/core/FixedMath.cpp engine/data/Json.cpp)
"${CXX:-c++}" -std=c++20 -O1 -Wall -I"$engine" -I"$engine/libraries/include" -I"$engine/third_party" \
  "$here/taiga/native/tests/Stage4Tests.cpp" "${srcs[@]/#/$engine/}" -o "$out/stage4_tests"
"$out/stage4_tests"
