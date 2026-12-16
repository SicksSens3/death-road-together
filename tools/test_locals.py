"""Check the two stock local variable compiler substitutions."""
import copy
import tempfile
import unittest
from pathlib import Path

import build
from tools import endurance


class LocalCompilerTests(unittest.TestCase):
    def test_idempotent_and_preserves_other_edits(self):
        path = 'deathforth/locals.df'
        extra = {'old': 'other', 'new': 'unchanged'}
        recipe = {'patches': {path: [extra.copy()]}}
        build.compile_local_access(recipe)
        first = copy.deepcopy(recipe)
        build.compile_local_access(recipe)
        self.assertEqual(recipe, first)
        other, write, read = recipe['patches'][path]
        self.assertEqual(other, extra)
        for edit, tokens in [(write, 'locals swap INDEX swaps- drop'), (read, 'locals INDEX picks nip')]:
            old, new = edit['old'].splitlines(), edit['new'].splitlines()
            self.assertEqual(old[::2], new[::2])
            self.assertIn('evaluate', old[1])
            instructions = new[1].strip().replace('locindex neg postpone literal', 'INDEX')
            self.assertEqual(instructions, ' '.join('postpone ' + w if w != 'INDEX' else w
                                                   for w in tokens.split()))

    def test_reject_stale_sandbox_before_launch(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            installed = root/'Online Mod/overlay/script-edits.json'
            installed.parent.mkdir(parents=True)
            expected = root/'script-edits.json'
            expected.write_bytes(b'new')
            installed.write_bytes(b'old')
            with self.assertRaisesRegex(ValueError, 'recipe differs'):
                endurance.verify_script_recipe(root, root)
            self.assertEqual(installed.read_bytes(), b'old')
            installed.write_bytes(expected.read_bytes())
            self.assertEqual(endurance.verify_script_recipe(root, root), endurance.digest(expected))

    def test_refuse_duplicate_or_conflicting_edits(self):
        recipe = {'patches': {}}
        build.compile_local_access(recipe)
        edits = recipe['patches']['deathforth/locals.df']
        edits.append(edits[0].copy())
        with self.assertRaises(ValueError):
            build.compile_local_access(recipe)
        edits.pop()
        edits[0]['new'] = 'changed'
        with self.assertRaises(ValueError):
            build.compile_local_access(recipe)
