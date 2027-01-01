"""Check the JNI boundary after Android code shrinking, including all DEX files."""
from collections import Counter
from pathlib import Path
import re
import subprocess
import zipfile


def verify_payload(apk, aab):
    with zipfile.ZipFile(apk) as package, zipfile.ZipFile(aab) as bundle:
        names = [n for n in package.namelist() if re.fullmatch(r'classes\d*\.dex', n)]
        paths = [n for n in bundle.namelist() if n.startswith('base/dex/') and n.endswith('.dex')]
        if 'classes.dex' not in names or sorted('base/dex/' + n for n in names) != sorted(paths):
            raise ValueError('APK and bundle DEX lists differ or are missing')
        for name in names:
            if package.read(name) != bundle.read('base/dex/' + name):
                raise ValueError('APK and bundle disagree for ' + name)
        return sum(package.getinfo(n).file_size for n in names)


def verify_mapping(aab, reports):
    # The AAB embeds the exact R8 mapping, even with obfuscation disabled.
    path = 'BUNDLE-METADATA/com.android.tools.build.obfuscation/proguard.map'
    mapping = (reports / 'mapping.txt').read_bytes()
    with zipfile.ZipFile(aab) as bundle:
        if not mapping or path not in bundle.namelist() or bundle.read(path) != mapping:
            raise ValueError('R8 mapping does not match bundle')
    with (reports / 'usage.txt').open() as removed:
        for line in removed:
            if line.startswith('com.sazeri.thumbmesh.'):
                raise ValueError('R8 removed application code from ' + line.strip())


def declarations(source):
    types = dict(Int='I', Float='F', Boolean='Z', Long='J', String='Ljava/lang/String;',
                 FloatArray='[F', IntArray='[I', Unit='V')
    result = Counter()
    for name, args, ret in re.findall(r'external fun (\w+)\(([^)]*)\)(?:\s*:\s*(\w+))?', source):
        params = ''.join(types[t] for t in re.findall(r':\s*(\w+)', args))
        result[name, '(' + params + ')' + types[ret or 'Unit']] += 1
    if not result or sum(result.values()) != source.count('external fun '):
        raise ValueError('Unrecognized NativeEngine declarations')
    return result


def check_bridge(expected, dump):
    # The SDK dexdump plain output labels every member with its declaring class.
    actual = Counter()
    owner = b'(in Lcom/sazeri/thumbmesh/core/NativeEngine;)'
    for line in dump:
        if owner not in line:
            continue
        name, desc, access = (next(dump, b'') for _ in range(3))
        if b'NATIVE' in access and b'PUBLIC' in access and b'STATIC' not in access:
            actual[name.split(b"'")[1].decode(), desc.split(b"'")[1].decode()] += 1
    if actual != expected:
        raise ValueError(f'Packaged JNI mismatch. Missing {expected - actual}, unexpected {actual - expected}')


def verify_dex(apk, aab, tools):
    size = verify_payload(apk, aab)
    source = Path(__file__).resolve().parents[1] / 'app/src/main/java/com/sazeri/thumbmesh/core/NativeEngine.kt'
    expected = declarations(source.read_text())
    with subprocess.Popen([tools / 'dexdump', '-e', '-n', apk], stdout=subprocess.PIPE) as process:
        check_bridge(expected, process.stdout)
        if process.wait():
            raise ValueError('Could not inspect release DEX')
    print(f'Identical APK and bundle DEX ({size} bytes), {sum(expected.values())} packaged JNI signatures verified')
