"""Prove the release checks reject mismatched code and JNI changes."""
from io import BytesIO
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile

from release_dex import check_bridge, declarations, verify_mapping, verify_payload


class ReleaseDexTests(unittest.TestCase):
    def test_bridge(self):
        expected = declarations('external fun nativeSave(path: String, copy: Boolean = true): Boolean')
        member = b"""    #3 : (in Lcom/sazeri/thumbmesh/core/NativeEngine;)
      name          : 'nativeSave'
      type          : '(Ljava/lang/String;Z)Z'
      access        : 0x0111 (PUBLIC FINAL NATIVE)
"""
        check_bridge(expected, BytesIO(member))
        for before, after in [(b'nativeSave', b'other'), (b'NativeEngine', b'Other'),
                              (b')Z', b')V'), (b';Z)', b';I)'), (b'NATIVE', b''),
                              (b'PUBLIC', b'PRIVATE'), (b'FINAL', b'STATIC')]:
            with self.subTest(change=before), self.assertRaisesRegex(ValueError, 'JNI mismatch'):
                check_bridge(expected, BytesIO(member.replace(before, after)))
        with self.assertRaisesRegex(ValueError, 'JNI mismatch'):
            check_bridge(expected, BytesIO(member * 2))

    def test_mapping(self):
        with tempfile.TemporaryDirectory() as tmp:
            reports = Path(tmp)
            bundle = reports / 'sample.aab'
            with ZipFile(bundle, 'w') as archive:
                archive.writestr('BUNDLE-METADATA/com.android.tools.build.obfuscation/proguard.map', b'right')
            usage = reports / 'usage.txt'
            usage.write_text('androidx.compose.material.icons.rounded.UnusedKt\n')
            mapping = reports / 'mapping.txt'
            mapping.write_bytes(b'right')
            verify_mapping(bundle, reports)
            usage.write_text('com.sazeri.thumbmesh.core.NativeEngine:\n    void nativeSave()\n')
            with self.assertRaisesRegex(ValueError, 'removed application code'):
                verify_mapping(bundle, reports)
            mapping.write_bytes(b'other')
            with self.assertRaisesRegex(ValueError, 'mapping does not match'):
                verify_mapping(bundle, reports)

    def test_multidex(self):
        with tempfile.TemporaryDirectory() as tmp:
            apk, aab = Path(tmp) / 'sample.apk', Path(tmp) / 'sample.aab'
            with ZipFile(apk, 'w') as archive:
                archive.writestr('classes.dex', b'1')
                archive.writestr('classes2.dex', b'2')
            for second in (b'2', b'wrong', None):
                with ZipFile(aab, 'w') as archive:
                    archive.writestr('base/dex/classes.dex', b'1')
                    if second is not None:
                        archive.writestr('base/dex/classes2.dex', second)
                if second == b'2':
                    self.assertEqual(verify_payload(apk, aab), 2)
                else:
                    with self.subTest(second=second), self.assertRaises(ValueError):
                        verify_payload(apk, aab)


if __name__ == '__main__':
    unittest.main()
