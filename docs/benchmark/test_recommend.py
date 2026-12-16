import unittest
from dataclasses import replace
from recommend import Trial, recommend


def fixture():
    return [Trial(name, 'fixture-v1', speed + delta, cpu, latency)
            for name, speed, cpu, latency in [('cpu2', 17, 20, .8), ('cpu4', 21, 40, .6), ('cpu9', 22, 80, .5)]
            for delta in (-.1, 0, .1)]


class SelectorTests(unittest.TestCase):
    def test_profiles(self):
        self.assertEqual(recommend(fixture(), 'fixture-v1')['profiles'],
                         {'performance': 'cpu9', 'balanced': 'cpu4', 'eco': 'cpu2'})

    def test_bad_trials_reject_candidate(self):
        for fields in ({'thermal': 'serious'}, {'admitted': False}, {'completed': False},
                       {'pressure': 'warning'}, {'swap_delta_mib': 129}, {'tokens': 255},
                       {'fresh': False}, {'cpu': float('nan')}, {'ttft': 0}, {'signature': 'old'}):
            with self.subTest(fields=fields):
                rows = fixture()
                rows[-1] = replace(rows[-1], **fields)
                self.assertIn('cpu9', recommend(rows, 'fixture-v1')['rejected'])

    def test_unstable(self):
        rows = fixture()
        rows[-1] = replace(rows[-1], decode=99)
        self.assertIn('cpu9', recommend(rows, 'fixture-v1')['rejected'])

    def test_abstain(self):
        self.assertEqual(recommend(fixture()[:2], 'fixture-v1')['profiles'], {})
        self.assertEqual(recommend(fixture(), 'other')['profiles'], {})

    def test_unverified_gpu_rejected(self):
        rows = [Trial('metal', 'fixture-v1', 99, 1, .2, backend='metal', verified=False)] * 3
        self.assertIn('metal', recommend(rows, 'fixture-v1')['rejected'])

    def test_gpu_unknown_not_eco(self):
        rows = fixture() + [Trial('metal', 'fixture-v1', 22, 1, .5, backend='metal')] * 3
        result = recommend(rows, 'fixture-v1')['profiles']
        self.assertEqual(result['performance'], 'metal')
        self.assertEqual(result['eco'], 'cpu2')

    def test_latency_constraint(self):
        rows = [replace(t, ttft=4) if t.candidate == 'cpu2' else t for t in fixture()]
        self.assertEqual(recommend(rows, 'fixture-v1')['profiles']['eco'], 'cpu4')


if __name__ == '__main__':
    unittest.main()
