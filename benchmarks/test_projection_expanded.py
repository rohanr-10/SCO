"""Development workload bridge qualification; fake transport, never model evidence."""
import argparse
import itertools
from pathlib import Path
import subprocess
import unittest

import run_projection_expanded as ex
import run_projection_trajectory as tr
from test_projection_adapter import Fake
from run_llama import ContractError

EXE = None
BIND = 'a'*64


class Tests(unittest.TestCase):
    def test_all_paths(self):
        count = 0
        for rows in ex.registry().values():
            for n in range(ex.STEPS):
                for choices in itertools.product('rp',repeat=n):
                    path = 'x'+''.join(choices)
                    self.assertEqual(ex.native(EXE,rows,path,BIND),{'fixture':ex.reference(rows,path)})
                    count += 1
        self.assertEqual(count,567)
        print('expanded independent manifest comparisons:',count)

    def test_expected_omissions(self):
        self.assertEqual(ex.replay.digest(ex.registry()),
                         "5e0b2606514f0f2ca5faf0c786ac50b28aaee450289bc99266c52b0ffd428509")
        expected = {'stable':5,'evolution':4,'scope':4,'authority':2,'envelope':2,
                    'history':0,'unique':0,'long':5,'instructions':0}
        for case,rows in ex.registry().items():
            f=ex.reference(rows,'xppppp')
            self.assertEqual(len(f['witnesses']),expected[case],case)
            self.assertEqual(len(f['full']),18)
            self.assertEqual(len(f['candidate']),18-expected[case])
            retained={m['id'] for m in f['candidate']}
            for source,witness in f['witnesses']:
                self.assertNotIn(source,retained)
                self.assertIn(witness,retained)
                self.assertLess(witness,source)
                self.assertEqual(rows[(source-2)//3][:5],rows[(witness-2)//3][:5])
            self.assertTrue(all(m['id'] in retained for m in f['full'] if m['id']%3!=2))

    def test_capture(self):
        for bos in (False,True):
            r=ex.capture(Fake(bos),EXE,{'template_date':ex.adapter.DATE})
            self.assertEqual(r['summary'],dict(episodes=9,checkpoints=54,selected=22,no_new_omission=32,different_dedup_gated=0,strict_suffix_savings_selected=22))
            self.assertEqual(r['totals']['gated'],r['totals']['simple_dedup'])
            self.assertLess(r['totals']['gated']['prompt_tokens'],r['totals']['full']['prompt_tokens'])
            self.assertEqual(r['completion_requests'],0)
            self.assertFalse(r['actual_cache_authority'])
            self.assertEqual(r['bos_present'],bos)
            for row in r['rows']:
                if row['gate']['conditional_candidate']:
                    self.assertEqual(row['gate']['original_reused'],row['gate']['candidate_reused'])
                    self.assertIsNotNone(row['local_delta'])
                if row['case'] in ('history','unique','instructions'):
                    self.assertEqual(row['selected'],'original')

    def test_collision(self):
        rows=ex.registry()['stable']; rows[1][4]=ex.V2
        with self.assertRaises(ContractError): ex.reference(rows,'xr')
        with self.assertRaises(subprocess.CalledProcessError): ex.native(EXE,rows,'xr',BIND)
        # Even if the conflicting delivery has no omission authority.
        rows[1][0]='U'
        with self.assertRaises(subprocess.CalledProcessError): ex.native(EXE,rows,'xr',BIND)

    def test_gate_prefix_loss(self):
        rows=ex.registry()['stable']; f=ex.reference(rows,'xr')
        arrays=[[1,2,3,4,5,6],[1,9,6],[1,2,3]]
        g=tr.expected_gate(f,1,*arrays)
        self.assertFalse(g['conditional_candidate'])
        self.assertEqual(ex.native(EXE,rows,'xr',BIND,arrays),dict(fixture=f,gate=g))
        # Retain path after rejected local optimization is distinct from dedup.
        self.assertNotEqual(ex.reference(rows,'xrr')['prior'],ex.reference(rows,'xpp')['prior'])

    def test_reject_path(self):
        # Deterministic adverse token shape: fixture content is preserved, but
        # candidate token IDs no longer preserve the prior token prefix.
        f=ex.reference(ex.registry()['stable'],'xr')
        target=ex.Renderer(Fake(),ex.adapter.DATE).render(f['candidate'])['prompt']
        class PrefixLoss(Fake):
            def call(self,path,payload):
                reply=super().call(path,payload)
                if path=='/tokenize' and payload['content']==target:
                    reply['tokens'][0]=999
                return reply
        r=ex.capture(PrefixLoss(),EXE,{'template_date':ex.adapter.DATE})
        stable=[row for row in r['rows'] if row['case']=='stable']
        self.assertFalse(stable[1]['gate']['conditional_candidate'])
        self.assertFalse(stable[1]['gate']['no_new_omission'])
        self.assertEqual(stable[1]['selected'],'original')
        self.assertFalse(stable[1]['dedup_equals_gated'])
        self.assertEqual(stable[2]['fixture']['prior'],stable[1]['fixture']['original'])
        self.assertGreater(r['summary']['different_dedup_gated'],0)

    def test_tampering(self):
        for mutation in ('date','role','drop','extra','drift','invalid'):
            with self.subTest(mutation=mutation), self.assertRaises(ContractError):
                ex.capture(Fake(mutation=mutation),EXE,{'template_date':ex.adapter.DATE})

    def test_native_input(self):
        row='\t'.join(ex.registry()['stable'][0]).encode('ascii')+b'\n'
        for mode,path,data in [('emit','x',b''),('emit','x',row+b'extra'),('emit','xrrrrrr',row),
                ('emit','x',row.replace(b'grant1',b'\x00')),('emit','x',row.replace(b'grant1',b'<|')),
                ('emit','x',row.replace(b'grant1',b'x'*65)),('emit','x',b'X'+row[1:]),
                ('assess','x',row+b'1 1 1 2 1 3'),('assess','x',row+b'1 -1 1 2 0'),
                ('assess','x',row+b'7169'),('assess','x',b'x'*300000)]:
            p=subprocess.run([str(EXE),mode,BIND,path],input=data,capture_output=True,timeout=15)
            self.assertNotEqual(p.returncode,0)


if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('--exe',type=Path,required=True); a=p.parse_args()
    EXE=a.exe.resolve(strict=True)
    unittest.main(argv=[__file__],verbosity=2)
