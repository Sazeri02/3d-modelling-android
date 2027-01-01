#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
./gradlew testDebugUnitTest lintDebug assembleDebug assembleDebugAndroidTest assembleRelease bundleRelease releaseInventory
python3 tools/verify_release.py
python3 tools/test_release_manifest.py
python3 tools/test_release_provenance.py
python3 tools/test_release_dex.py
python3 tools/test_device_results.py
python3 tools/test_device_health.py
python3 tools/test_device_exports.py
