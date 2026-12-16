"""Guard the confirmation boundary in generated map-edge script edits."""
import copy
import unittest

import build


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
