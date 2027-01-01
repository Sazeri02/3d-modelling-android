"""Bind the unsigned build, symbols and inputs in a machine-readable release record."""
import csv
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

from release_provenance import ENGINE as LIB, GRAPHICS, LOCK, RUNTIME, TARGETS, verify_inputs, verify_packages

ABIS = tuple(TARGETS)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def build_id(data, inspector):
    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / LIB
        binary.write_bytes(data)
        notes = subprocess.check_output([inspector, "-n", binary], text=True)
        match = re.search(r"Build ID:\s*([0-9a-fA-F]+)", notes)
        if not match:
            raise ValueError("Native binary has no build ID")
        return match[1].lower()


def verify_symbols(apk, aab, symbols, inspector):
    identities = {}
    with zipfile.ZipFile(symbols) as debug, zipfile.ZipFile(apk) as package, zipfile.ZipFile(aab) as bundle:
        for abi in ABIS:
            path = f"lib/{abi}/{LIB}"
            binary = package.read(path)
            if binary != bundle.read("base/" + path):
                raise ValueError(f"Release APK and bundle disagree for {abi}")
            key = build_id(binary, inspector)
            if key != build_id(debug.read(f"{abi}/{LIB}.dbg"), inspector):
                raise ValueError(f"Native symbols do not match {abi}")
            identities[abi] = key
    return identities


def write_manifest(root, sdk, apk, aab, badging):
    ndk = re.search(r'ndkVersion\s*=\s*"([^"]+)"', (root / "app/build.gradle.kts").read_text())[1]
    llvm = sdk / f"ndk/{ndk}/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf"
    inspector = shutil.which("readelf") or (llvm if llvm.is_file() else None)
    if not inspector:
        raise RuntimeError("Install readelf or use the Linux NDK")
    outputs = root / 'app/build/outputs'
    symbols = outputs / 'native-debug-symbols/release/native-debug-symbols.zip'
    ids = verify_symbols(apk, aab, symbols, inspector)
    app, code, version = re.search(
        r"package: name='([^']+)' versionCode='(\d+)' versionName='([^']+)'", badging
    ).groups()
    with (root / 'docs/release-dependencies.tsv').open() as source:
        rows = list(csv.DictReader(source, delimiter="\t"))
    if not rows:
        raise ValueError("Missing runtime components")
    components = []
    # Gradle can return the same runtime artifact through multiple variants.
    # Retain the raw inventory for comparison. CycloneDX requires unique entries.
    by_coordinate = {}
    for row in rows:
        group, name, ver = row["module"].split(":")
        package = f"pkg:maven/{group}/{name}@{ver}?type={Path(row['artifact']).suffix[1:]}"
        if package in by_coordinate:
            if by_coordinate[package] != row["sha256"]:
                raise ValueError(f"Conflicting runtime hashes for {package}")
            continue
        by_coordinate[package] = row["sha256"]
        components.append({
            "type": "library", "group": group, "name": name, "version": ver,
            "purl": package,
            "hashes": [{"alg": "SHA-256", "content": row["sha256"]}],
        })
    inputs = verify_inputs(root, ndk)
    verify_packages(apk, aab, inputs)
    print('Verified native inventory and third-party notices in APK and bundle.')
    for component in components:
        coordinate = ':'.join(component[k] for k in ('group', 'name', 'version'))
        pom = inputs['apache2PomSha256'][coordinate]
        component['licenses'] = [{'license': {'id': 'Apache-2.0'}}]
        properties = [{'name': 'thumbmesh:pom-sha256', 'value': pom}]
        if coordinate.startswith('com.google.guava:listenablefuture:'):
            parent = inputs['apache2PomSha256']['com.google.guava:guava-parent:26.0-android']
            properties.append({'name': 'thumbmesh:parent-pom-sha256', 'value': parent})
        if coordinate.startswith('androidx.graphics:graphics-path:'):
            for abi in ABIS:
                path = f'lib/{abi}/{GRAPHICS}'
                properties.append({'name': 'thumbmesh:sha256:' + path, 'value': inputs['nativeSha256'][path]})
        component['properties'] = properties
    record = (root / 'engine/third_party/manifold/README.md').read_text()
    tag = re.search(r"manifold/tree/v([0-9.]+)\. ", record)[1]
    digest = re.search(r"Source archive SHA-256 ([0-9a-f]{64})", record)[1]
    components.append({
        "type": "library", "name": "Manifold", "version": tag,
        "purl": f"pkg:github/elalish/manifold@v{tag}",
        "licenses": [{"license": {"id": "Apache-2.0"}}],
        "properties": [{"name": "thumbmesh:source-archive-sha256", "value": digest}],
    })
    with zipfile.ZipFile(apk) as package:
        for abi in ABIS:
            components.append({
                "type": "library", "name": RUNTIME, "version": ndk,
                "licenses": [{"expression": "Apache-2.0 WITH LLVM-exception"}],
                "bom-ref": f"ndk-{ndk}-{abi}",
                "properties": [{"name": "thumbmesh:abi", "value": abi}],
                "hashes": [{"alg": "SHA-256", "content": sha256(package.read(f"lib/{abi}/libc++_shared.so"))}],
            })
    inventory = {
        "bomFormat": "CycloneDX", "specVersion": "1.5", "version": 1,
        "metadata": {"component": {"type": "application", "name": app, "version": version}},
        "components": components,
        "properties": [{"name": "thumbmesh:provenance-sha256", "value": sha256((root / LOCK).read_bytes())}],
    }
    reports = root / "app/build/reports"
    bom = reports / "runtime.cdx.json"
    bom.write_text(json.dumps(inventory, indent=2, sort_keys=True) + "\n")
    receipt = {
        "applicationId": app, "versionCode": int(code), "versionName": version,
        "signing": "unsigned", "nativeBuildIds": ids,
        "sha256": {file.name: sha256(file.read_bytes()) for file in (apk, aab, symbols, bom)},
    }
    (reports / "unsigned-build.json").write_text(json.dumps(receipt, indent=2, sort_keys=True) + "\n")
    print("Matched both APK and bundle to native symbols.", len(components), "component entries recorded.")
