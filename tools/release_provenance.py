"""Check both Android packages against the recorded third-party inputs."""
from collections import Counter
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
from xml.etree import ElementTree
import zipfile

TARGETS = {"arm64-v8a": "aarch64-linux-android", "x86_64": "x86_64-linux-android"}
GRAPHICS = 'libandroidx.graphics.path.so'
RUNTIME = 'libc++_shared.so'
ENGINE = 'libthumbmesh_native.so'
LOCK = 'docs/release-provenance.json'
INVENTORY = 'docs/release-dependencies.tsv'
VENDOR = 'engine/third_party/manifold'
NOTICES = 'app/src/main/assets/licenses'


def digest(data):
    return hashlib.sha256(data).hexdigest()


def vendor_files(root):
    vendor = root / VENDOR
    return {f.relative_to(vendor).as_posix(): digest(f.read_bytes())
            for f in sorted(vendor.rglob('*')) if f.is_file()}


def verify_inputs(root, ndk):
    record = json.loads((root / LOCK).read_text())
    if digest((root / INVENTORY).read_bytes()) != record['inventorySha256']:
        raise ValueError('Dependency inventory changed. Review licenses and native inputs.')
    if record['ndk'] != ndk:
        raise ValueError('NDK version changed. Review libc++ and LLVM notices.')
    if vendor_files(root) != record['manifoldFiles']:
        raise ValueError('Manifold sources differ from the recorded subset')
    notices = {f.name: digest(f.read_bytes()) for f in (root / NOTICES).iterdir() if f.is_file()}
    if notices != record['notices']:
        raise ValueError('Third-party notices changed. Review the release inputs.')
    return record


def verify_packages(apk, aab, record):
    expected = {f'lib/{abi}/{name}' for abi in TARGETS for name in (ENGINE, GRAPHICS, RUNTIME)}
    notices = {'assets/licenses/' + name: sha for name, sha in record['notices'].items()}
    with zipfile.ZipFile(apk) as package, zipfile.ZipFile(aab) as bundle:
        for archive, prefix in [(package, ''), (bundle, 'base/')]:
            files = archive.namelist()
            native = Counter(name for name in files if name.lower().endswith('.so'))
            required = Counter(prefix + path for path in expected)
            if native != required:
                raise ValueError(f'Unexpected native inventory. Extra {native-required}, missing {required-native}')
            fonts = [name for name in files if name.lower().endswith(('.ttf', '.otf', '.ttc', '.woff', '.woff2'))]
            if fonts:
                raise ValueError(f'Review new bundled font licenses: {fonts}')
            for path, sha in notices.items():
                if files.count(prefix + path) != 1 or digest(archive.read(prefix + path)) != sha:
                    raise ValueError('Missing, duplicate or stale notice ' + path)
        for path in sorted(expected):
            data = package.read(path)
            if data != bundle.read('base/' + path):
                raise ValueError('APK and bundle disagree for ' + path)
            if not path.endswith('/' + ENGINE) and digest(data) != record['nativeSha256'][path]:
                raise ValueError('Unrecorded third-party binary ' + path)


# Offline regeneration uses local Gradle inputs. The ordinary build only needs the record.
def cached(cache, module, filename, sha=None):
    matches = {digest(f.read_bytes()): f for f in cache.joinpath(*module.split(':')).glob('*/' + filename)}
    if sha is None and len(matches) == 1:
        return next(iter(matches.values()))
    if sha in matches:
        return matches[sha]
    raise ValueError(f'Missing or ambiguous dependency input: {module} {filename}')


def pom_license(cache, module):
    _, name, version = module.split(':')
    pom = cached(cache, module, f'{name}-{version}.pom')
    xml = ElementTree.parse(pom)
    licenses = xml.findall('./{*}licenses/{*}license')
    if not licenses:
        parent = xml.find('./{*}parent')
        if parent is None:
            raise ValueError('No declared license for ' + module)
        inherited = ':'.join(parent.findtext('{*}' + k) for k in ('groupId', 'artifactId', 'version'))
        if inherited != 'com.google.guava:guava-parent:26.0-android' or module != 'com.google.guava:listenablefuture:1.0':
            raise ValueError('Review new parent POM for ' + module)
        return {**pom_license(cache, inherited), module: digest(pom.read_bytes())}
    names = [item.findtext('{*}name') for item in licenses]
    if names not in (['The Apache Software License, Version 2.0'], ['The Apache License, Version 2.0']):
        raise ValueError(f'Review declared licenses for {module}: {names}')
    if not re.fullmatch(r'https?://www\.apache\.org/licenses/LICENSE-2\.0\.txt', licenses[0].findtext('{*}url') or ''):
        raise ValueError('Review license URL for ' + module)
    return {module: digest(pom.read_bytes())}


def record_inputs(root, archive):
    ndk = re.search(r'ndkVersion\s*=\s*"([^"]+)"', (root / 'app/build.gradle.kts').read_text())[1]
    toolkit = Path(os.environ['ANDROID_HOME']) / 'ndk' / ndk
    tools = toolkit / 'toolchains/llvm/prebuilt/linux-x86_64'
    cache = Path(os.environ.get('GRADLE_USER_HOME', Path.home() / '.gradle')) / 'caches/modules-2/files-2.1'
    inventory = root / INVENTORY
    poms, binaries = {}, {}
    with inventory.open() as source:
        for row in csv.DictReader(source, delimiter='\t'):
            module = row['module']
            artifact = cached(cache, module, row['artifact'], row['sha256'])
            poms.update(pom_license(cache, module))
            if module.startswith('androidx.graphics:graphics-path:'):
                with zipfile.ZipFile(artifact) as aar:
                    for abi in TARGETS:
                        binaries[f'lib/{abi}/{GRAPHICS}'] = digest(aar.read(f'jni/{abi}/{GRAPHICS}'))
    with tempfile.TemporaryDirectory() as work:
        for abi, arch in TARGETS.items():
            original = tools / 'sysroot/usr/lib' / arch / RUNTIME
            stripped = Path(work) / RUNTIME
            subprocess.run([tools / 'bin/llvm-strip', '--strip-unneeded', original, '-o', stripped], check=True)
            binaries[f'lib/{abi}/{RUNTIME}'] = digest(stripped.read_bytes())
    vendor = root / VENDOR
    readme = (vendor / 'README.md').read_text()
    version = re.search(r'manifold/tree/v([0-9.]+)\. ', readme)[1]
    if 'Source archive SHA-256 ' + digest(archive.read_bytes()) not in readme:
        raise ValueError('Manifold archive does not match the pinned digest')
    files = vendor_files(root)
    with tarfile.open(archive) as source:
        for name, sha in files.items():
            if name != 'README.md' and digest(source.extractfile('manifold-' + version + '/' + name).read()) != sha:
                raise ValueError('Manifold source mismatch: ' + name)
    notices = root / NOTICES
    if (notices / 'Manifold-Apache-2.0.txt').read_bytes() != (vendor / 'LICENSE').read_bytes():
        raise ValueError('Manifold license mismatch')
    llvm = (notices / 'LLVM.txt').read_bytes()
    if not llvm or llvm not in (toolkit / 'NOTICE.toolchain').read_bytes():
        raise ValueError('LLVM notice mismatch')
    return {'ndk': ndk, 'inventorySha256': digest(inventory.read_bytes()), 'nativeSha256': binaries,
            'apache2PomSha256': poms, 'manifoldFiles': files,
            'notices': {f.name: digest(f.read_bytes()) for f in notices.iterdir() if f.is_file()}}


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description='Print updated release inputs for review, without editing the lock.')
    parser.add_argument('manifold_archive', type=Path)
    args = parser.parse_args()
    print(json.dumps(record_inputs(Path(__file__).resolve().parents[1], args.manifold_archive), indent=2, sort_keys=True))
