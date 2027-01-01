"""Check the release verifier against mismatched artifacts without altering the real files."""
from pathlib import Path
import json
import shutil
import tempfile
import zipfile

from release_manifest import ABIS, LIB, verify_symbols
from release_provenance import GRAPHICS, LOCK, RUNTIME, digest

outputs = Path(__file__).resolve().parents[1] / "app/build/outputs"
symbols = outputs / "native-debug-symbols/release/native-debug-symbols.zip"
apk = outputs / "apk/release/app-release-unsigned.apk"
aab = outputs / "bundle/release/app-release.aab"


def require_refusal(bundle, archive, reason):
    try:
        verify_symbols(apk, bundle, archive, shutil.which("readelf") or "llvm-readelf")
    except ValueError as exc:
        if reason not in str(exc):
            raise
        print("Expected refusal", exc)
    else:
        raise RuntimeError("Mismatched release artifacts passed verification")


with tempfile.TemporaryDirectory() as tmp:
    wrong = Path(tmp) / "other-symbols.zip"
    with zipfile.ZipFile(symbols) as original, zipfile.ZipFile(wrong, "w") as mixed:
        for abi, other in zip(ABIS, reversed(ABIS)):
            mixed.writestr(f"{abi}/{LIB}.dbg", original.read(f"{other}/{LIB}.dbg"))
    require_refusal(aab, wrong, "Native symbols do not match")
    with zipfile.ZipFile(wrong, "w") as mixed:
        mixed.writestr(f"base/lib/{ABIS[0]}/{LIB}", b"other build")
    require_refusal(wrong, symbols, "APK and bundle disagree")

entries = json.loads((outputs.parent / "reports/runtime.cdx.json").read_text())["components"]
if len({json.dumps(item, sort_keys=True) for item in entries}) != len(entries):
    raise ValueError("CycloneDX components must be unique")
print("Unique inventory entries", len(entries))

# The inventory must carry the declared licenses and the native inputs behind the shipped bytes.

root = outputs.parents[2]
lock = root / LOCK
bom = json.loads((outputs.parent / 'reports/runtime.cdx.json').read_text())
if {'name': 'thumbmesh:provenance-sha256', 'value': digest(lock.read_bytes())} not in bom['properties']:
    raise ValueError('Missing provenance hash')
if not all(item.get('licenses') for item in entries):
    raise ValueError('Missing runtime license metadata')
graphics, = [item for item in entries if item['name'] == 'graphics-path']
for abi in ABIS:
    with zipfile.ZipFile(aab) as bundle:
        path = f'lib/{abi}/{GRAPHICS}'
        if {'name': 'thumbmesh:sha256:' + path, 'value': digest(bundle.read('base/' + path))} not in graphics['properties']:
            raise ValueError('Missing graphics hash for ' + abi)
        lib, = [c for c in entries if c['name'] == RUNTIME and c['bom-ref'].endswith('-' + abi)]
        if lib['hashes'][0]['content'] != digest(bundle.read(f'base/lib/{abi}/{RUNTIME}')):
            raise ValueError('Missing C++ runtime hash for ' + abi)
print('All declared licenses and both native dependency pairs recorded')
