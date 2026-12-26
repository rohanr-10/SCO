"""Protocol tests only: mocked generation, real native historical fixtures."""
import argparse
import copy
from pathlib import Path
import unittest

import run_projection_inference as inf
import run_projection_trajectory as tr
import run_projection_restoration as audit
import run_projection_adapter as adapter
from run_llama import ContractError
from test_projection_adapter import Fake

EXE=None

class MeasuredFake:
    def __init__(self, fail=None, wrong=None, length=None):
        self.calls=0; self.prior=None; self.fail=fail; self.wrong=wrong; self.length=length
    def call(self,path,payload):
        assert path=='/completion'
        n=self.calls; self.calls+=1
        assert payload['cache_prompt']==(n%4!=0) and payload['id_slot']==0
        tokens=payload['prompt']; step=n%4
        reuse=inf.seq.reuse_bounds(tokens,self.prior if step else None,2)[0]
        self.prior=tokens
        if self.fail==n: reuse=len(tokens)
        return dict(truncated=False,tokens_evaluated=len(tokens),model='mock',
                    content='wrong' if n==self.wrong else inf.EXPECTED[step],
                    stop_type='limit' if n==self.length else 'eos',
                    timings=dict(prompt_n=len(tokens)-reuse,cache_n=reuse,predicted_n=2,prompt_ms=1,predicted_ms=1))

class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.report=tr.capture(Fake(),EXE,{'template_date':adapter.DATE})
        cls.restored=audit.analyze(cls.report,EXE)
        cls.jobs=inf.schedule(cls.report,cls.restored)
    def test_schedule(self):
        self.assertEqual(len(self.jobs),18)
        for j in self.jobs:
            self.assertEqual(len(j['prompts']),4)
            if j['arm']=='restore':
                for i,r in enumerate(x for x in self.report['rows'] if x['case']==j['case']):
                    self.assertEqual(j['prompts'][i],audit.tokens(r,'full' if i>=j['restore_at'] else 'gated'))
        r=copy.deepcopy(self.report); r['rows'][0]['renders']['simple_dedup']['tokens'][0]+=1
        with self.assertRaises(ContractError): inf.schedule(r,self.restored)
    def test_complete(self):
        s=MeasuredFake(); r=inf.campaign(s,self.jobs,None)
        self.assertEqual(s.calls,72); self.assertTrue(r['summary']['complete'])
        self.assertEqual(r['summary']['new_strict_errors'],0)
        self.assertEqual(len(r['summary']['restoration']),6)
        self.assertEqual(r['summary']['cache_bound_violations'],0)
        self.assertFalse(r['summary']['actual_cache_authority'])
    def test_failure_partial(self):
        s=MeasuredFake(fail=5); r=inf.campaign(s,self.jobs,None)
        self.assertEqual(s.calls,6); self.assertEqual(r['summary']['attempted_requests'],6)
        self.assertEqual(r['summary']['completed_requests'],5); self.assertFalse(r['summary']['complete'])
    def test_quality(self):
        r=inf.campaign(MeasuredFake(wrong=4,length=5),self.jobs,None)
        self.assertTrue(r['summary']['complete']); self.assertEqual(r['summary']['new_strict_errors'],2)
    def test_recapture(self):
        inf.recapture(Fake(),self.report,EXE)
        with self.assertRaises(ContractError): inf.recapture(Fake(bos=True),self.report,EXE)
    def test_cache_bounds(self):
        class Outside(MeasuredFake):
            def call(self,path,payload):
                r=super().call(path,payload)
                if payload['cache_prompt']:
                    r['timings']['cache_n']=0; r['timings']['prompt_n']=len(payload['prompt'])
                return r
        r=inf.campaign(Outside(),self.jobs,None)
        self.assertTrue(r['summary']['complete']); self.assertGreater(r['summary']['cache_bound_violations'],0)

if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('--exe',type=Path,required=True); a=p.parse_args()
    EXE=a.exe.resolve(strict=True); unittest.main(argv=[__file__],verbosity=2)
