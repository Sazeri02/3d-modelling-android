#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
python3 tools/verify_contract.py
profile=${1:-Release}
san=OFF
case "$profile" in
    Debug) san=ON ;;
    Release) ;;
    *) echo "Use Debug or Release"; exit 2 ;;
esac
dir="build/engine-$profile"
cmake -S engine -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE="$profile" \
    -DTHUMBMESH_BUILD_TESTS=ON -DTHUMBMESH_SANITIZE="$san"
cmake --build "$dir" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-2}"
ASAN_OPTIONS=quarantine_size_mb=32 ctest --test-dir "$dir" --output-on-failure
node tools/validate_assets.cjs "$dir/seams.glb" "$dir/packed.glb" "$dir/within-budget.glb"
