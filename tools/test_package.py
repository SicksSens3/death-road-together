import json
from pathlib import Path
import tempfile
import unittest
import zipfile

if __package__:
    from . import package as p
else:
    import package as p


class Release(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.src = self.root/'Online Mod'
        self.zip = self.root/'check.zip'
        for name in p.FILES:
            f = self.src/name
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(b'fixture')
        for name in p.LICENSES.values():
            (self.root/name).write_bytes(b'license')
        self.manifest = self.src/'overlay-manifest.json'
        self.manifest.write_text(json.dumps({
            'files': {k: p.digest(b'fixture') for k in p.OVERLAY},
            'startup_helpers': {k: p.digest(b'fixture') for k in p.HELPERS}}))

    def pack(self):
        p.package(self.root, '2.7.1', self.zip)

    def test_exact(self):
        self.pack()
        with zipfile.ZipFile(self.zip) as z:
            self.assertEqual(len(z.namelist()), 27)
            self.assertIsNone(z.testzip())

    def test_repeat_build(self):
        self.pack()
        first = self.zip.read_bytes()
        self.pack()
        self.assertEqual(first, self.zip.read_bytes())
        with zipfile.ZipFile(self.zip) as z:
            self.assertTrue(all(i.date_time == (1980, 1, 1, 0, 0, 0) for i in z.infolist()))

    def test_pollution(self):
        for k in ['cloud/local.bin', 'config/access.ini', 'config/main-game.txt',
                  'install.json', 'reports/result.txt', 'tests/SmokeProfile/1.save',
                  'Profile/1.save', 'online.log', 'GameCache/cache.dat']:
            with self.subTest(k=k):
                f = self.src/k
                f.parent.mkdir(exist_ok=True, parents=True)
                f.write_bytes(b'sentinel')
                self.assertRaises(ValueError, self.pack)
                self.assertFalse(self.zip.exists())
                f.unlink()
                if f.parent.name not in ('config', 'Online Mod'):
                    f.parent.rmdir()

    def test_bad_hash(self):
        (self.src/'overlay/party.df').write_bytes(b'changed')
        self.assertRaises(ValueError, self.pack)

    def test_bad_manifest(self):
        self.manifest.write_bytes(b'{"files":{},"files":{}}')
        self.assertRaises(ValueError, self.pack)

    def test_missing(self):
        (self.src/'Remove Online.cmd').unlink()
        self.assertRaises(ValueError, self.pack)

    def test_marker(self):
        for codec in ['utf-8', 'utf-16le']:
            (self.src/'Setup Online.cmd').write_bytes('test.pdb'.encode(codec))
            self.assertRaises(ValueError, self.pack)

    def test_link(self):
        f = self.src/'Setup Online.cmd'
        f.unlink()
        f.hardlink_to(self.root/'LICENSE')
        self.assertRaises(ValueError, self.pack)


if __name__ == '__main__':
    unittest.main()
