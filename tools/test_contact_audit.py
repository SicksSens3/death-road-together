import unittest
from tools.contact_audit import analyze

class Contacts(unittest.TestCase):
    def test_obstacle_evidence_is_scoped_to_selected_action(self):
        base = ',1,10,0,4,0,3,16,65,7'
        trace = ['QAcontact,1'+base+',65,0', 'QAswingGate,2'+base+',1',
                 'QAswingGate,3'+base.replace(',16,', ',17,')+',0']
        a = analyze(trace)['by_seat']['P4-swing']
        self.assertEqual(a['unapplied_with_obstacle'], 1)
        self.assertEqual(a['selected_without_later_apply'], 1)
        self.assertFalse(a['unapplied_without_obstacle'])
        a = analyze(trace+['QAapply,4'+base])['by_seat']['P4-swing']
        self.assertFalse(a['unapplied_with_obstacle'])

    def test_obstacle_distance_needs_the_same_target_and_nonexempt_state(self):
        base = ',1,10,0,4,0,3,16,65,7'
        trace = ['QAcontact,1'+base+',65,0', 'QAswingGate,2'+base+',1']
        for sample in (',1,1', ',0,0', ',0,1'):
            result = analyze(trace+['QAobstacle,3'+base+sample])['by_seat']['P4-swing']
            self.assertEqual(result['nearer_obstacle_all_queries'], int(sample == ',0,1'))
        result = analyze(trace+['QAobstacle,3'+base[:-1]+'8,0,1'])['by_seat']['P4-swing']
        self.assertFalse(result['nearer_obstacle_all_queries'])

    def test_selection_lifetime_and_disposition(self):
        base = ',1,10,0,3,1,12,7,65,'
        trace = ['QAcontact,1'+base+'4,65,0', 'QAapply,2'+base+'4',
                 'D,3'+base+'4,0,7,7,1', 'D,4'+base+'4,2,7,5,1',
                 'QAcontact,5'+base+'5,65,1', 'QAapply,6'+base+'5',
                 'QAcontact,7'+base+'6,10,0', 'QAcontact,8'+base+'6,10,0',
                 'QAcontact,9'+base+'7,65,0']
        a = analyze(trace)['by_seat']['P3-shot']
        self.assertEqual(a['contact_targets'], 4)
        self.assertEqual(a['not_selected_at_query_end'], 1)
        self.assertEqual(a['selected_without_later_apply'], 1)
        self.assertEqual(a['selected_with_callback'], 1)
        self.assertEqual(a['selected_apply_without_callback'], 1)
        self.assertEqual(a['apply_without_later_damage_call'], 1)
        self.assertEqual(a['positive_loss'], 1)
        self.assertEqual(a['zero_request'], 1)
        self.assertFalse(a['repeat_positive_pairs'])

    def test_dead_contact_does_not_hide_live_or_earlier_callbacks(self):
        base = ',1,10,0,2,0,3,16,65,7'
        for t, hp, expected in [(1, 0, 'dead_probe_only'), (3, 0, 'unprobed_dead'),
                                (1, 2, 'unprobed_live_request')]:
            lines = ['QAdead,'+str(t)+base+',65,0', 'D,2'+base+f',1,{hp},0,1']
            a = analyze(lines)['by_seat']['P2-swing']
            self.assertEqual(a[expected], 1)
            self.assertFalse(a['selected_targets'])
            self.assertFalse(a['contact_targets'])
        a = analyze(['D,2'+base+',0,4,4,1'])['by_seat']['P2-swing']
        self.assertEqual(a['unprobed_zero_request'], 1)

    def test_do_not_credit_invalid_or_unrelated_damage(self):
        base = ',1,10,0,2,0,3,16,65,7'
        trace = ['D,1'+base+',1,7,6,1', 'QAapply,2'+base,
                 'D,3'+base.replace(',16,', ',17,')+',1,6,6,0',
                 'D,4'+base.replace(',16,', ',0,')+',1,5,4,1',
                 'D,5'+base.replace(',16,', ',18,')+',1,0,0,1']
        r = analyze(trace)
        self.assertEqual(r['unattributed_records'], 1)
        self.assertEqual(r['by_seat']['P2-swing']['already_dead'], 1)
        self.assertFalse(r['by_seat']['P2-swing']['positive_without_loss'])
        self.assertEqual(r['by_seat']['P2-swing']['apply_without_later_damage_call'], 1)
        self.assertEqual(r['by_seat']['P2-swing']['unresolved_health'], 1)
        with self.assertRaises(ValueError):
            analyze(['D,1,2'])
