"""Offline path oracle and replay/capture contract tests; no real-model evidence."""
import argparse
import copy
import itertools
from pathlib import Path
from types import SimpleNamespace
import random
import sys
import tempfile
import unittest
from unittest.mock import patch

import run_trajectory as tr
import run_replay as replay
import run_sequential as seq
from run_llama import ContractError
from test_replay import FakeServer


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest=dict(schema='sco-sequential-development-manifest-v1',source_tree_operator=tr.BASE_TREE,
                          engine_revision_operator=tr.ENGINE,corpus_sha256=tr.CORPUS,fixtures=replay.corpus(EXE),
                          settings=dict(repeats=2,n_predict=replay.N_PREDICT,max_prompt=replay.MAX_PROMPT,arms=['F','O']))
        s=FakeServer()
        cls.rows=tr.capture(s,EXE,cls.manifest)
        assert not s.calls
        cls.catalog=dict(schema='sco-trajectory-token-catalog-v1',manifest_sha256=replay.digest(cls.manifest),
                         rows_sha256=replay.digest(cls.rows),rows=cls.rows)
        # Synthesized accounting from the rendered fake prompts, with no generated suffix reuse.
        rows=[]
        for a in ('F','O'):
            for j in range(2):
                for name in replay.EPISODES:
                    prior=None
                    for r in (r for r in cls.rows if r['episode']==name):
                        used='O' if a=='O' and 'O' in r['choices'] else 'F'
                        p=r['choices'][used]
                        bounds=seq.reuse_bounds(p,prior,0 if prior is None else 2)
                        rows.append(dict(episode=name,checkpoint=r['checkpoint'],repeat=j,arm=a,approved=used=='O',
                                         cache_requested=prior is not None,tokens=len(p),original_tokens=len(r['choices']['F']),
                                         cached_tokens=bounds[0],processed_tokens=len(p)-bounds[0],generated_tokens=2,
                                         conditional_cached_bounds=bounds,conditional_cache_consistent=True))
                        prior=p
        arms={a:{**{k:sum(r[k] for r in rows if r['arm']==a) for k in ('processed_tokens','cached_tokens')},
                 'requests':74,'prompt_tokens':sum(r['tokens'] for r in rows if r['arm']==a)} for a in ('F','O')}
        cls.report=dict(schema='sco-sequential-development-results-v1',manifest_sha256=replay.digest(cls.manifest),
                        complete=True,errors=[],cache_observation_gate_pass=True,quality_gate_pass=False,
                        completed_requests=148,planned_requests=148,rows=rows,arms=arms)

    def test_oracle_exhaustive(self):
        rng=random.Random(844)
        count=0
        for _ in range(1000):
            steps=[]
            for _ in range(rng.randrange(1,8)):
                f=[rng.randrange(3) for _ in range(rng.randrange(2,8))]
                c={'F':f}
                if rng.randrange(2):
                    c['O']=[rng.randrange(3) for _ in range(rng.randrange(1,len(f)))]
                steps.append(c)
            g=rng.randrange(5)
            for b in (0,1):
                brute=min((tr.path_cost(steps,p,g)[b],p.count('O'),p) for p in itertools.product(*(tuple(s) for s in steps)))
                got=tr.optimal(steps,g,b)
                self.assertEqual((tr.path_cost(steps,got,g)[b],got.count('O'),got),brute)
                count+=1
        self.assertEqual(count,2000)

    def test_restoration_counterexample(self):
        steps=[{'F':[1,2,3,4,5,6],'O':[1,5,6]}, {'F':[1,2,3,4,5,6,7,8]}]
        r=tr.evaluate(steps,0)
        self.assertEqual(r['full']['new_tokens_upper'],8)
        self.assertEqual(r['always_eligible']['new_tokens_upper'],10)
        self.assertEqual(r['greedy_dominance']['path'],'OF')
        self.assertEqual(r['restoration_reserve']['path'],'FF')
        self.assertEqual(r['oracle_upper']['path'],'FF')

    def test_stable_reduction(self):
        steps=[{'F':[1,2,3,4,5],'O':[1,5]}, {'F':[1,2,3,4,5,6,7],'O':[1,5,6,7]}]
        r=tr.evaluate(steps,0)
        self.assertEqual(r['oracle_upper']['path'],'OO')
        self.assertEqual(r['oracle_upper']['new_tokens_upper'],4)
        self.assertEqual(r['full']['new_tokens_upper'],7)

    def test_unknown_suffix_and_ties(self):
        self.assertEqual(tr.work([1,2,3,4],[1,2],128),(1,2))
        steps=[{'F':[1,2]}, {'F':[1,2,3,4],'O':[1,3,4]}]
        self.assertEqual(tr.online(steps,'greedy_dominance',128),('F','F'))
        self.assertEqual(tr.optimal(steps,0,1),('F','F'))

    def test_online_no_future(self):
        steps=[{'F':[1,2,3,4,5],'O':[1,5]}, {'F':[1,2,3,4,5,6,7],'O':[1,5,6,7]}, {'F':[1,2,3,4,5,6,7,8]}]
        for p in tr.POLICIES:
            for n in range(1,len(steps)+1):
                self.assertEqual(tr.online(steps,p,128)[:n],tr.online(steps[:n],p,128))

    def test_invalid(self):
        for steps in ([],[{'O':[1]}],[{'F':[True]}],[{'F':[1,-1]}],[{'F':[1],'O':[1]}],
                      [{'F':[1]*7169}],[{'F':[1]}]*257):
            with self.assertRaises(ContractError):
                tr.evaluate(steps,0)
        for g in (-1,True,129):
            with self.assertRaises(ContractError):
                tr.evaluate([{'F':[1]}],g)

    def test_capture_reconcile(self):
        result=tr.analyze(self.manifest,self.catalog,self.report)
        self.assertEqual(len(self.rows),37)
        self.assertEqual(sum('O' in r['choices'] for r in self.rows),10)
        self.assertEqual(len(result['episodes']),12)
        self.assertFalse(result['actual_cache_authority'])
        self.assertFalse(result['live_cache_aware_qualified'])
        self.assertFalse(result['historical_quality_gate_pass'])
        self.assertEqual(result['historical_measured'],self.report['arms'])
        self.assertEqual(result['policies']['full']['conditional_delta_interval_vs_full'],[0,0])
        for e in result['episodes']:
            p=e['policies']
            self.assertLessEqual(p['oracle_upper']['new_tokens_upper'],p['full']['new_tokens_upper'])
            self.assertLessEqual(p['oracle_lower']['new_tokens_lower'],p['full']['new_tokens_lower'])

    def test_capture_rejects_render(self):
        with self.assertRaises(ContractError):
            tr.capture(FakeServer('reorder'),EXE,self.manifest)

    def test_catalog_tampering(self):
        c=copy.deepcopy(self.catalog)
        c['rows'][0]['choices']['F'][0]+=1
        with self.assertRaises(ContractError):
            tr.analyze(self.manifest,c,self.report)
        c=copy.deepcopy(self.catalog)
        c['rows'][0]['choices']['O']=[1]
        c['rows_sha256']=replay.digest(c['rows'])
        with self.assertRaises(ContractError):
            tr.analyze(self.manifest,c,self.report)

    def test_historical_tampering(self):
        for field,value in [('complete',False),('manifest_sha256','wrong'),('completed_requests',147)]:
            r=copy.deepcopy(self.report);r[field]=value
            with self.assertRaises(ContractError):
                tr.analyze(self.manifest,self.catalog,r)
        for field,value in [('tokens',0),('cached_tokens',1),('approved',True),('conditional_cached_bounds',[0,1]),('repeat',True)]:
            r=copy.deepcopy(self.report);r['rows'][0][field]=value
            with self.assertRaises(ContractError):
                tr.analyze(self.manifest,self.catalog,r)
        r=copy.deepcopy(self.report);r['rows'][1]=r['rows'][0]
        with self.assertRaises(ContractError):
            tr.analyze(self.manifest,self.catalog,r)

    def test_capture_cli_registration(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            model=root/'model';model.write_bytes(b'model')
            engine=root/'engine';engine.write_bytes(b'engine')
            args=SimpleNamespace(source_tree=tr.BASE_TREE,engine_revision=tr.ENGINE,server_config='fake',
                                 port=8087,timeout=300,repeats=2)
            m=seq.register(args,EXE,EXE,model,engine)
            report=copy.deepcopy(self.report)
            report['manifest_sha256']=replay.digest(m)
            replay.write_new(root/'m',m);replay.write_new(root/'r',report)
            argv=['run_trajectory.py','--capture','--manifest',str(root/'m'),'--catalog',str(root/'c'),
                  '--historical-report',str(root/'r'),'--output',str(root/'o'),'--exe',str(EXE),
                  '--shadow-exe',str(EXE),'--model-file',str(model),'--engine-bin',str(engine)]
            s=FakeServer()
            with patch.object(sys,'argv',argv), patch.object(tr,'Server',return_value=s), \
                    patch.object(seq,'preflight',return_value={'actual_cache_authority':False}) as preflight:
                self.assertEqual(tr.main(),0)
                self.assertEqual(preflight.call_count,2)
                self.assertEqual(s.render_count,47)
                self.assertFalse(s.calls)
            (root/'c').unlink();(root/'o').unlink()
            model.write_bytes(b'wrong model')
            with patch.object(sys,'argv',argv), patch.object(tr,'Server',side_effect=AssertionError('network')):
                with self.assertRaises(ContractError):
                    tr.main()
            self.assertFalse((root/'c').exists())
            self.assertFalse((root/'o').exists())

    def test_offline_cli_no_network(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            for name,obj in [('m',self.manifest),('c',self.catalog),('r',self.report)]:
                replay.write_new(root/name,obj)
            args=['run_trajectory.py','--manifest',str(root/'m'),'--catalog',str(root/'c'),
                  '--historical-report',str(root/'r'),'--output',str(root/'o')]
            with patch.object(sys,'argv',args), patch.object(tr,'Server',side_effect=AssertionError('network')):
                self.assertEqual(tr.main(),0)
                self.assertFalse(tr.read(root/'o')['live_cache_aware_qualified'])
                with self.assertRaises(ContractError):
                    tr.main()
            (root/'bad').write_text('{"a":1,"a":2}',encoding='utf-8')
            with self.assertRaises(ContractError):
                tr.read(root/'bad')


if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--exe',type=Path,required=True);a=p.parse_args()
    EXE=a.exe.resolve(strict=True)
    unittest.main(argv=[sys.argv[0]],verbosity=2)
