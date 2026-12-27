"""Final development protocol qualification (mock transport, native gate)."""
import argparse
import copy
from pathlib import Path
import unittest

import run_projection_final as final
import run_projection_expanded as ex
from run_llama import ContractError
from test_projection_adapter import Fake

EXE=None


class Measured:
    def __init__(self,jobs,fail=None,wrong=None,limit=None):
        self.sequence=[(j,i) for j in jobs for i in range(ex.STEPS)]
        self.calls=0; self.prior=None; self.fail=fail; self.wrong=wrong; self.limit=limit
    def call(self,path,payload):
        n=self.calls; self.calls+=1; j,i=self.sequence[n]
        assert path=='/completion' and payload['prompt']==j['prompts'][i] and payload['seed']==j['seeds'][i]
        assert payload['cache_prompt']==(i>0) and payload['id_slot']==0
        p=payload['prompt']; reuse=ex.seq.reuse_bounds(p,self.prior if i else None,2)[0]; self.prior=p
        if n==self.fail: reuse=len(p)
        return dict(truncated=False,tokens_evaluated=len(p),model='mock',
                    content='wrong' if n==self.wrong else j['expected'][i],
                    stop_type='limit' if n==self.limit else 'eos',
                    timings=dict(prompt_n=len(p)-reuse,cache_n=reuse,predicted_n=2,prompt_ms=1,predicted_ms=1))


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.report=ex.capture(Fake(),EXE,{'template_date':ex.adapter.DATE})
        cls.jobs=final.schedule(cls.report)
        cls.prep=final.prepare(Fake(),cls.report,EXE)

    def test_replay(self):
        final.validate(self.report,EXE)
        r=copy.deepcopy(self.report); r['totals']['full']['prompt_tokens']+=1
        with self.assertRaises(ContractError): final.validate(r,EXE)

    def test_preparation(self):
        self.assertEqual(len(self.prep),162)
        for p in self.prep:
            self.assertGreaterEqual(p['preparation_ms'],0)
            self.assertAlmostEqual(sum(p[k] for k in ('manifest_ms','render_ms','gate_ms')),p['preparation_ms'],places=8)
        with self.assertRaises(ContractError): final.prepare(Fake(bos=True),self.report,EXE)
        for r in self.report['rows']:
            ep=self.report['registry'][r['case']]; i=r['checkpoint']
            self.assertEqual(final.baseline(ep,i,False),r['fixture']['full'])
            self.assertEqual(final.baseline(ep,i,True),r['dedup']['candidate'])
        ep=ex.registry()['stable']; ep[1][4]=ex.V2
        with self.assertRaises(ContractError): final.baseline(ep,1,True)

    def test_counterexample(self):
        o,c,prior=[1,2,3,4,5,6],[1,2,9,6],[1,2]
        bounds,suffix=final.worst_suffix(o,c,prior,32)
        self.assertEqual(bounds,[-3,1]); self.assertEqual(suffix,[3,4,5])
        ep=ex.registry()['stable']; fixture=ex.reference(ep,'xr')
        gate=ex.tr.expected_gate(fixture,1,o,c,prior)
        self.assertTrue(gate['conditional_candidate'])
        r=dict(registry={'stable':ep},binding='a'*64,rows=[
            dict(case='stable',checkpoint=0,gate=dict(conditional_candidate=False),renders={'original':{'tokens':prior}},selected='original'),
            dict(case='stable',checkpoint=1,gate=gate,renders={'original':{'tokens':o},'candidate':{'tokens':c}},
                 selected='candidate',local_delta=bounds,fixture=fixture,path='xr')])
        w=final.counterexamples(r,EXE)
        self.assertEqual(len(w),1); self.assertEqual(w[0]['candidate_extra_new_tokens'],1)
        self.assertTrue(w[0]['native_rejected']); self.assertFalse(w[0]['actual_residency'])
        self.assertEqual(final.counterexamples(self.report,EXE),[])

    def test_schedule(self):
        self.assertEqual(len(self.jobs),18)
        self.assertEqual(sum(len(j['prompts']) for j in self.jobs),108)
        self.assertEqual(sum(len(j['arms'])==2 for j in self.jobs),9)
        r=copy.deepcopy(self.report); r['rows'][1]['renders']['simple_dedup']['tokens'][0]+=1
        jobs=final.schedule(r); self.assertEqual(len(jobs),19)
        self.assertEqual(sum(len(j['prompts']) for j in jobs),114)
        self.assertEqual(sum(len(j['arms'])==2 for j in jobs),8)

    def test_complete(self):
        server=Measured(self.jobs); r=final.campaign(server,self.jobs,None,self.prep)
        s=r['summary']; self.assertTrue(s['complete']); self.assertEqual(server.calls,108)
        self.assertEqual(s['shared_inference_requests'],54)
        self.assertEqual(s['gated_processed_delta_vs_dedup'],0)
        self.assertEqual(s['strict_differences_vs_dedup'],0)
        self.assertEqual(s['distinct_optimizer_decision'],'no_go_identical_paths')
        self.assertEqual(s['cache_bound_violations'],0)
        self.assertFalse(s['live_cache_aware_qualified'])
        for a in final.ARMS: self.assertEqual(s[a]['strict_correct'],54)

    def test_partial(self):
        r=final.campaign(Measured(self.jobs,fail=7),self.jobs,None,self.prep)
        self.assertFalse(r['summary']['complete']); self.assertEqual(r['summary']['completed_requests'],7)
        self.assertEqual(r['summary']['attempted_requests'],8)

    def test_quality(self):
        for a,e,stop,want in [('SQLite.','SQLite','eos',(False,True)),(' SQLite ','SQLite','eos',(True,True)),
                              ('The Atlas database is SQLite.','SQLite','eos',(False,False)),
                              ('SQLite','SQLite','limit',(False,False)),('SQLite..','SQLite','eos',(False,False))]:
            self.assertEqual(final.score(a,e,stop),want)
        s=final.campaign(Measured(self.jobs,wrong=6,limit=7),self.jobs,None,self.prep)['summary']
        self.assertTrue(s['complete']); self.assertEqual(s['gated']['new_strict_errors_vs_full'],2)
        self.assertEqual(s['simple_dedup']['new_strict_errors_vs_full'],2)


if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('--exe',type=Path,required=True); a=p.parse_args()
    EXE=a.exe.resolve(strict=True); unittest.main(argv=[__file__],verbosity=2)
