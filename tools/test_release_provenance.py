"""Exercise dependency and package verification with disposable inputs."""
from io import BytesIO
import json
from pathlib import Path
import tempfile
import unittest
import warnings
from zipfile import ZipFile

from release_provenance import (
    ENGINE, GRAPHICS, INVENTORY, LOCK, NOTICES, RUNTIME, TARGETS, VENDOR,
    digest, pom_license, verify_inputs, verify_packages,
)


def package(entries, prefix=''):
    data = BytesIO()
    with ZipFile(data, 'w') as archive:
        for path, payload in entries:
            archive.writestr(prefix + path, payload)
    return data


class ProvenanceTests(unittest.TestCase):
    def setUp(self):
        self.libs = {f'lib/{abi}/{name}': (abi + name).encode()
                     for abi in TARGETS for name in (ENGINE, GRAPHICS, RUNTIME)}
        self.lock = {'nativeSha256': {name: digest(data) for name, data in self.libs.items()},
                     'notices': {'example.txt': digest(b'notice')}}
        self.files = {**self.libs, 'assets/licenses/example.txt': b'notice'}

    def compare(self, apk, bundle):
        verify_packages(package(apk), package(bundle, 'base/'), self.lock)

    def test_every_library_matches(self):
        self.compare(self.files.items(), self.files.items())
        for path in self.libs:
            changed = {**self.files, path: b'wrong'}
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, 'APK and bundle disagree'):
                self.compare(self.files.items(), changed.items())
            if not path.endswith('/' + ENGINE):
                with self.subTest(path=path), self.assertRaisesRegex(ValueError, 'Unrecorded third-party'):
                    self.compare(changed.items(), changed.items())

    def test_exact_native_inventory(self):
        files = list(self.files.items())
        with warnings.catch_warnings():
            warnings.filterwarnings('ignore', message='Duplicate name:')
            for changed in [files[1:], files + [files[0]], files + [('lib/arm64-v8a/extra.so', b'new')]]:
                for apk, bundle in [(files, changed), (changed, files)]:
                    with self.assertRaisesRegex(ValueError, 'native inventory'):
                        self.compare(apk, bundle)

    def test_notices_and_fonts(self):
        files = list(self.files.items())
        with self.assertRaisesRegex(ValueError, 'notice'):
            self.compare(files, files[:-1])
        with self.assertRaisesRegex(ValueError, 'notice'):
            self.compare(files[:-1] + [(files[-1][0], b'changed')], files)
        with self.assertRaisesRegex(ValueError, 'font'):
            self.compare(files, files + [('assets/font.WOFF2', b'new')])

    def test_pinned_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            original = Path(__file__).resolve().parents[1]
            for path in [LOCK, INVENTORY, VENDOR, NOTICES]:
                source = original / path
                for f in ([source] if source.is_file() else source.rglob('*')):
                    if f.is_file():
                        dest = root / f.relative_to(original)
                        dest.parent.mkdir(parents=True, exist_ok=True)
                        dest.write_bytes(f.read_bytes())
            ndk = json.loads((root / LOCK).read_text())['ndk']
            verify_inputs(root, ndk)
            with self.assertRaisesRegex(ValueError, 'NDK'):
                verify_inputs(root, 'other')
            for path, message in [(INVENTORY, 'inventory'), (VENDOR + '/LICENSE', 'Manifold'),
                                  (NOTICES + '/LLVM.txt', 'notices')]:
                f = root / path
                content = f.read_bytes()
                f.write_bytes(content + b'changed')
                with self.assertRaisesRegex(ValueError, message):
                    verify_inputs(root, ndk)
                f.write_bytes(content)

    def test_pom_review(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            path = root / 'org/example/1/cache/example-1.pom'
            path.parent.mkdir(parents=True)
            doc = ('<project><licenses><license><name>The Apache License, Version 2.0</name>'
                   '<url>https://www.apache.org/licenses/LICENSE-2.0.txt</url></license></licenses></project>')
            path.write_text(doc)
            self.assertIn('org:example:1', pom_license(root, 'org:example:1'))
            for changed in ['<project/>', doc.replace('Apache', 'Other'), doc.replace('apache.org', 'other.org')]:
                path.write_text(changed)
                with self.assertRaisesRegex(ValueError, 'license'):
                    pom_license(root, 'org:example:1')


if __name__ == '__main__':
    unittest.main()
