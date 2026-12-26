"""Mock transport qualification, including independent native path enumeration."""
import argparse
import itertools
from pathlib import Path
import subprocess
import unittest

import run_projection_trajectory as tr
import run_projection_adapter as adapter
from test_projection_adapter import Fake
from run_llama import native, ContractError

EXE=None
BIND='a'*64


class Tests(unittest.TestCase):
    def test_all_paths(self):
        count=0
        for case in tr.CASES:
            for n in range(tr.STEPS):
                for choices in itertools.product('rp',repeat=n):
                    path='x'+''.join(choices)
                    self.assertEqual(native(EXE,'emit',case,BIND,path),{'fixture':tr.reference(case,path)})
                    count+=1
        self.assertEqual(count,90)
        print('native manifest path comparisons:',count)

    def test_capture(self):
        for bos in (False,True):
            result=tr.capture(Fake(bos),EXE,{'template_date':adapter.DATE})
            self.assertEqual(result['summary']['checkpoints'],24)
            self.assertEqual(result['summary']['selected'],8)
            self.assertEqual(result['summary']['no_new_omission'],16)
            self.assertEqual(result['completion_requests'],0)
            self.assertFalse(result['actual_cache_authority'])
            self.assertEqual(result['bos_present'],bos)
            t=result['totals']
            self.assertEqual(t['gated']['omitted_deliveries'],8)
            self.assertEqual(t['simple_dedup'],t['gated'])
            self.assertLess(t['gated']['prompt_tokens'],t['full']['prompt_tokens'])
            for r in result['rows']:
                if r['case'] in ('mixed','unique','protected'):
                    self.assertEqual(r['selected'],'original')
                if r['selected']=='candidate':
                    self.assertEqual(r['gate']['original_reused'],r['gate']['candidate_reused'])
            # Compare against the actual independent full path, not a local retain-new counterfactual.
            last=next(r for r in result['rows'] if r['case']=='repeat' and r['checkpoint']==3)
            self.assertEqual(len(last['fixture']['full']),12)
            self.assertEqual(len(last['fixture']['original']),10)
            self.assertEqual(len(last['fixture']['candidate']),9)

    def test_tampering(self):
        for mutation in ('date','role','drop','extra','drift','invalid'):
            with self.subTest(mutation=mutation),self.assertRaises(ContractError):
                tr.capture(Fake(mutation=mutation),EXE,{'template_date':adapter.DATE})

    def test_native_input(self):
        for path,data in [('x',b''),('x',b'1 1 1 2 1 3'),('xr',b'1 1 1 2 0'),
                          ('xr',b'1 -1 1 2 1 3'),('xr',b'1 1 1 2 1 3 extra'),('xrrrr',b'1 1 1 2 0')]:
            p=subprocess.run([str(EXE),'assess','repeat',BIND,path],input=data,capture_output=True,timeout=15)
            self.assertNotEqual(p.returncode,0)

    def test_gate_prefix_loss(self):
        f=tr.reference('repeat','xr')
        arrays=[[1,2,3,4,5,6],[1,9,6],[1,2,3]]
        g=tr.expected_gate(f,1,*arrays)
        self.assertFalse(g['conditional_candidate'])
        self.assertEqual(tr.assess(EXE,'repeat',BIND,'xr',arrays),dict(fixture=f,gate=g))

    def test_work(self):
        self.assertEqual(tr.work([1,2,3,4],[1,2]),dict(prompt_tokens=4,prior_only_new=2,new_tokens_lower=1,new_tokens_upper=2))
        self.assertEqual(tr.work([1,9,3],[1,2]),dict(prompt_tokens=3,prior_only_new=2,new_tokens_lower=2,new_tokens_upper=2))
        self.assertEqual(tr.work([1,2],[]),dict(prompt_tokens=2,prior_only_new=2,new_tokens_lower=2,new_tokens_upper=2))


if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('--exe',type=Path,required=True); a=p.parse_args()
    EXE=a.exe.resolve(strict=True)
    unittest.main(argv=[__file__],verbosity=2)
