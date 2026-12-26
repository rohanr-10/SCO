"""Offline replay, native restore and exact coupled-work oracle tests."""
import argparse
import copy
import itertools
from pathlib import Path
import random
import json
import subprocess
import sys
import tempfile
import unittest

import run_projection_restoration as rr
import run_projection_trajectory as tr
import run_projection_adapter as adapter
from test_projection_adapter import Fake
from run_llama import ContractError, native, sha
from run_cache import common_prefix

EXE=None


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.report=tr.capture(Fake(),EXE,{'template_date':adapter.DATE})

    def test_replay_and_restore(self):
        rr.validate(self.report,EXE)
        r=rr.analyze(self.report,EXE)
        self.assertEqual(r['summary']['restoration_scenarios'],6)
        self.assertEqual(r['summary']['local_candidates'],8)
        self.assertFalse(r['actual_cache_authority'])
        self.assertEqual(r['completion_requests'],0)
        for s in r['scenarios']:
            self.assertGreater(s['restored_prior_omissions'],0)
            self.assertGreater(s['restore']['prompt_tokens'],s['gated']['prompt_tokens'])
            self.assertFalse(s['recovery']['projection_enabled'])
            self.assertTrue(s['recovery']['future_retain_all'])
            self.assertEqual(s['restore_step']['prompt_tokens'],s['full_step']['prompt_tokens'])
        for x in r['local']:
            self.assertLess(x['delta'][0],0)

    def test_native_all_paths(self):
        count=0
        for case in tr.CASES:
            for i in range(tr.STEPS):
                for path in itertools.product('rp',repeat=i):
                    path='x'+''.join(path)
                    f=tr.reference(case,path)
                    result=native(EXE,'restore',case,'a'*64,path)
                    self.assertEqual(result,dict(restored=f['full'],restored_prior_omissions=3*i-len(f['prior']),
                                                projection_enabled=False,future_retain_all=True))
                    count+=1
        self.assertEqual(count,90)
        print('native restoration paths:',count)

    def test_tampering(self):
        for field in ('totals','summary','path','tokens','prompt','authority'):
            with self.subTest(field=field):
                r=copy.deepcopy(self.report)
                if field=='totals': r['totals']['gated']['prompt_tokens']+=1
                elif field=='summary': r['summary']['selected']+=1
                elif field=='path': r['rows'][1]['path']='xp'
                elif field=='tokens': r['rows'][0]['renders']['candidate']['tokens'][0]+=1
                elif field=='prompt': r['rows'][0]['renders']['candidate']['prompt']+='bad'
                else: r['actual_cache_authority']=True
                with self.assertRaises(ContractError): rr.validate(r,EXE)

    def test_cli_registration(self):
        root=Path(__file__).resolve().parent
        config=dict(template_date=adapter.DATE,source_tree_operator=rr.BASE_TREE,
                    engine_revision_operator=adapter.ENGINE,model_sha256=adapter.MODEL_SHA,
                    registry='d6a-six-authored-four-step-v1',generated_suffix_bound=tr.G,
                    tokenization=dict(add_special=False,parse_special=True,with_pieces=False),
                    exe_sha256=sha(EXE),runner_files={n:sha(root/n) for n in rr.RUNNERS})
        report=tr.capture(Fake(),EXE,config)
        with tempfile.TemporaryDirectory() as d:
            source=Path(d)/'source.json'; out=Path(d)/'out.json'
            source.write_text(json.dumps(report),encoding='utf-8')
            args=[sys.executable,'-B',str(root/'run_projection_restoration.py'),
                  '--historical',str(source),'--historical-exe',str(EXE),'--exe',str(EXE),'--output',str(out)]
            self.assertEqual(subprocess.run(args,capture_output=True,timeout=60).returncode,0)
            self.assertEqual(json.loads(out.read_text())['summary']['restoration_scenarios'],6)
            self.assertNotEqual(subprocess.run(args,capture_output=True,timeout=60).returncode,0)
            out.unlink()
            report['configuration']['exe_sha256']='0'*64
            source.write_text(json.dumps(report),encoding='utf-8')
            self.assertNotEqual(subprocess.run(args,capture_output=True,timeout=60).returncode,0)
            self.assertFalse(out.exists())

    def test_coupled_bruteforce(self):
        rng=random.Random(9041)
        for _ in range(3000):
            prior=[rng.randrange(2) for _ in range(rng.randint(1,4))]
            p=(prior if rng.randrange(2) else [])+[rng.randrange(2) for _ in range(rng.randint(1,5))]
            q=(prior if rng.randrange(2) else [])+[rng.randrange(2) for _ in range(rng.randint(1,5))]
            g=rng.randrange(5)
            ds=[]
            for n in range(g+1):
                for s in itertools.product(range(3),repeat=n):
                    resident=prior+list(s)
                    def work(x): return len(x)-min(common_prefix(x,resident),len(x)-1)
                    ds.append(work(q)-work(p))
            self.assertEqual(rr.coupled_delta(p,q,prior,g),[min(ds),max(ds)])
        print('coupled suffix oracle comparisons: 3000')

    def test_coupled_controls(self):
        self.assertEqual(rr.coupled_delta([1,2,3,4],[1,2,9],[1,2],2),[-1,0])
        self.assertEqual(rr.coupled_delta([1,2,3,4,5],[1,2,9],[1,2],2),[-2,0])
        for g in (-1,True,tr.G+1):
            with self.assertRaises(ContractError): rr.coupled_delta([1],[1],[1],g)


if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('--exe',type=Path,required=True); a=p.parse_args()
    EXE=a.exe.resolve(strict=True)
    unittest.main(argv=[__file__],verbosity=2)
