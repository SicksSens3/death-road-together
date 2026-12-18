import tempfile
from pathlib import Path
import unittest

from tools import lookup_order as order


class LookupOrderTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folders = []
        for label in ('control', 'probe'):
            root = Path(temp.name)/label
            folder = root/'profile_1/.madgarden/DR2C'
            folder.mkdir(parents=True)
            (root/'preserve-failure.txt').touch()
            (folder/'dr2c_log_test.txt').write_bytes(
                b'\xf3ERROR: not found at " '+order.MISSING.encode()+
                b' " in INTERPRET on line 123, stack: [ private ]\nCALL TRACE:\n  <example>: private\n')
            self.folders.append(folder)
        self.probe = self.folders[1]
        for tag in ('before', 'lookup'):
            fields = {'compile': str(int(tag == 'before')), 'callback': 'seen',
                      'depth': '3' if tag == 'before' else '0'}
            fields.update({f'check{i}': str(int(i < 5)) for i in range(6)})
            for key, value in fields.items():
                (self.probe/f'{tag}-{key}.txt').write_bytes(value.encode())

    def test_callback_is_distinct_from_compile_sample(self):
        row = order.compare(*self.folders, boot=True)
        self.assertTrue(row['before']['compiling'])
        self.assertEqual(row['before']['depth'], '3')
        self.assertFalse(row['callback']['compiling'])
        self.assertEqual(row['callback']['found'], [True]*5+[False])
        self.assertNotIn('private', str(row))
        self.assertNotIn(order.MISSING, str(row))

    def test_different_stack_fails_even_if_trace_equal(self):
        path = self.probe/'dr2c_log_test.txt'
        path.write_bytes(path.read_bytes().replace(b'[ private ]', b'[ extra private ]'))
        with self.assertRaises(ValueError):
            order.compare(*self.folders, boot=True)

    def test_reject_malformed_sample(self):
        (self.probe/'lookup-depth.txt').write_bytes(b'private')
        with self.assertRaisesRegex(ValueError, 'Unexpected callback value'):
            order.compare(*self.folders, boot=True)

    def test_reject_spontaneous_failure(self):
        path = self.probe/'dr2c_log_test.txt'
        path.write_bytes(path.read_bytes().replace(order.MISSING.encode(), b'different'))
        with self.assertRaisesRegex(ValueError, 'Not the deliberate'):
            order.compare(*self.folders, boot=True)

    def test_controls_differ_by_immediate_probe(self):
        self.assertTrue(order.trigger(True).endswith(order.trigger(False)))
        self.assertNotEqual(order.trigger(True), order.trigger(False))
        self.assertEqual(order.callback_edit(boot=True)['new'].count('find if drop '), 2*len(order.CHECKS))
        self.assertNotIn('drqa-before', order.callback_edit(boot=False)['new'])
