"""Guard the confirmation boundary in generated menu and exit script edits."""
import copy
import unittest

import build


class UpgradeBackTests(unittest.TestCase):
    def test_escape_uses_only_existing_leave_or_return_actions(self):
        recipe = {'patches': {}}
        build.bind_upgrade_back(recipe)
        once = copy.deepcopy(recipe)
        build.bind_upgrade_back(recipe)
        self.assertEqual(recipe, once)
        allowed = {'choice( "Leave for now" )choice',
                   'choice( "Leave this thing be" )choice',
                   'choice( "BACK" )choice <- exit cyoa-choice-handler!'}
        pages = {path.split('/')[-1]: edits for path, edits in recipe['patches'].items()}
        self.assertEqual(set(pages), {'perk1.df', 'perk2.df', 'perk3.df', 'trait1.df',
                                      'perktrait.df', 'gnome.df'})
        for page, edits in pages.items():
            self.assertEqual(len(edits), 2 if page in ('perktrait.df', 'gnome.df') else 1)
            for edit in edits:
                self.assertIn(edit['old'], allowed)
                self.assertEqual(edit['new'], edit['old']+' back-esc')
        pages['perk2.df'][0]['new'] = 'conflict'
        with self.assertRaises(ValueError):
            build.bind_upgrade_back(recipe)


class WalkExitTests(unittest.TestCase):
    def test_no_car_loss_until_commit(self):
        source = {'patches': {}}
        build.defer_vehicle_loss(source)
        first = copy.deepcopy(source)
        build.defer_vehicle_loss(source)
        self.assertEqual(source, first)
        edit, = source['patches']['deathforth/mission-events.df']
        self.assertIn('walk-try-end-mission', edit['old'])
        script = edit['new']
        self.assertEqual(script.count('vehicle.which!'), 1)
        self.assertEqual(script.count('stack-road-action'), 1)
        self.assertIn(': dr-walk-and-abandon end-mission dr-forfeit-car ;', script)
        self.assertIn('walk-try-end-mission dr-forfeit-car exit', script)
        self.assertIn('ZOMBOTOWN if dr-walk-and-abandon exit then', script)
        self.assertIn('absentees dup not if 2drop dr-walk-and-abandon exit then', script)
        vote = script.split('cyoa-start', 1)[1]
        stay, go = vote.split('"Just GO!"')
        self.assertIn('Stay and find them.', stay)
        self.assertNotIn('handler!', stay)
        self.assertNotIn('dr-forfeit-car', vote)
        self.assertEqual(vote.count('dr-walk-and-abandon'), 1)
        self.assertIn("' dr-walk-and-abandon cyoa-choice-handler!", go)

    def test_conflicting_edit(self):
        source = {'patches': {}}
        build.defer_vehicle_loss(source)
        source['patches']['deathforth/mission-events.df'][0]['new'] = 'conflict'
        with self.assertRaises(ValueError):
            build.defer_vehicle_loss(source)
