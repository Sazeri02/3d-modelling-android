"""Check the unsigned APK and AAB produced by the release build."""
import re
import os
from pathlib import Path
import struct
import subprocess
import zipfile
from release_manifest import write_manifest
from release_dex import verify_dex, verify_mapping

project = Path(__file__).resolve().parents[1]
outputs = project / 'app/build/outputs'
apk = outputs / 'apk/release/app-release-unsigned.apk'
aab = outputs / 'bundle/release/app-release.aab'
sdk = Path(os.environ['ANDROID_HOME'])
tools = sdk / 'build-tools/35.0.0'
badging = subprocess.check_output([tools/'aapt', 'dump', 'badging', apk], text=True)
assert int(re.search(r"targetSdkVersion:'(\d+)'", badging)[1]) >= 36
assert 'application-debuggable' not in badging
subprocess.run([tools/'zipalign','-c','-P','16','4',apk],check=True)
assert (project/'docs/release-dependencies.tsv').read_bytes() == (
    outputs.parent/'reports/release-dependencies.tsv').read_bytes(), 'Review releaseInventory changes'
with zipfile.ZipFile(outputs/'native-debug-symbols/release/native-debug-symbols.zip') as symbols:
    for abi in ['arm64-v8a','x86_64']:
        assert symbols.getinfo(abi+'/libthumbmesh_native.so.dbg').file_size > 0
for path in (apk, aab):
    with zipfile.ZipFile(path) as archive:
        found = set()
        for license in ('THIRD_PARTY.txt', 'Manifold-Apache-2.0.txt', 'LLVM.txt'):
            suffix = 'assets/licenses/' + license
            expected = (project/'app/src/main'/suffix).read_bytes()
            assert expected and archive.read(('base/' if path == aab else '') + suffix) == expected
        for entry in archive.infolist():
            if not re.match(r'(base/)?lib/[^/]+/[^/]+\.so$',entry.filename):
                continue
            data = archive.read(entry)
            assert data[:6] == b'\x7fELF\x02\x01'
            phoff, = struct.unpack_from('<Q',data,32)
            stride, count = struct.unpack_from('<HH',data,54)
            loads = 0
            for i in range(count):
                kind, _, offset, virtual, _, _, _, align = struct.unpack_from('<IIQQQQQQ',data,phoff+i*stride)
                if kind != 1:
                    continue
                assert align >= 16384 and (virtual-offset)%16384 == 0, entry.filename
                loads += 1
            assert loads
            if entry.filename.endswith('/libthumbmesh_native.so'):
                found.add(entry.filename.split('/')[-2])
            print(path.name,entry.filename,loads,'aligned LOAD segments')
        assert found == {'arm64-v8a','x86_64'}
verify_mapping(aab, outputs / "mapping/release")
verify_dex(apk, aab, tools)
write_manifest(project, sdk, apk, aab, badging)
print('Packaging checks passed. Signing and device tests are separate gates.')
