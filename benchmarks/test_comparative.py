"""Offline protocol and policy tests; fake completions are not model evidence."""
import argparse
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import run_comparative as comp
import run_replay as replay
from run_llama import ContractError
from test_replay import FakeServer


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.fixtures=replay.corpus(EXE)
        cls.by={(f['episode'],f['checkpoint']):f for f in cls.fixtures}

    def test_corpus_identity(self):
        self.assertEqual(replay.digest(self.fixtures),'2779641aef2ac163dde1be8dfd0dd4784e4f95cec3d1a1ba8e656f455b803e9b')

    def test_format_diagnostic(self):
        self.assertTrue(comp.format_match(' No. ','no'))
        self.assertTrue(comp.format_match('YES.','yes'))
        for a,e in [('no..','no'),('no, yes','no'),('SQLite.','SQLite'),('yes','no')]:
            self.assertFalse(comp.format_match(a,e))

    def test_dedup(self):
        messages=self.by['repeat',2]['original']
        retained=comp.dedup(messages)
        self.assertNotIn(2,[m['id'] for m in retained])
        self.assertIn(3,[m['id'] for m in retained])
        self.assertEqual(retained[-4:],messages[-4:])
        self.assertEqual([m for m in retained if m['role']!='user'],[m for m in messages if m['role']!='user'])
        self.assertEqual(comp.dedup(retained),retained)

    def test_whole_turn(self):
        def m(i,role): return dict(id=i,role=role,kind='plain_text',content=str(i))
        full=[m(i,r) for i,r in enumerate(('system','user','user','assistant','user','assistant','user','assistant','user'),1)]
        protected={1,6,7,8,9}
        got=comp.oldest_turn(full,protected)
        self.assertEqual([m['id'] for m in got],[1,5,6,7,8,9])
        self.assertIsNone(comp.oldest_turn(got,protected))
        self.assertEqual(len(full),9)

    def test_no_grants_truncation(self):
        f=self.by['history',2]
        r=comp.request(FakeServer(),EXE,f,'T',8401)
        self.assertEqual(r['tokens'],r['original_tokens'])
        self.assertEqual(r['target_delta_tokens'],0)
        self.assertFalse(r['removed_sources'])

    def test_candidate_fallback(self):
        f=self.by['repeat',2]
        for arm in ('T','D'):
            r=comp.request(FakeServer('drop_candidate'),EXE,f,arm,8401)
            self.assertEqual(r['tokens'],r['original_tokens'])
            self.assertFalse(r['removed_sources'])
            self.assertIn('render_rejected',r['reason'] if arm=='D' else r['target_reason'])

    def test_all_partitions_and_targets(self):
        reduced={'T':0,'D':0}
        for f in self.fixtures:
            o=comp.request(FakeServer(),EXE,f,'O',8401)
            for arm in ('T','D'):
                r=comp.request(FakeServer(),EXE,f,arm,8401)
                self.assertLessEqual(r['tokens'],r['original_tokens'])
                self.assertFalse(set(r['removed_sources']) & {m['id'] for m in f['original'][-4:]})
                self.assertNotIn(1,r['removed_sources'])
                if arm=='T': self.assertEqual(r['target_tokens'],o['tokens'])
                if r['removed_sources']: reduced[arm]+=1
        self.assertTrue(all(reduced.values()),reduced)

    def test_baseline_obligation_audit(self):
        history=self.by['history',2]
        d=comp.request(FakeServer(),EXE,history,'D',8401)
        self.assertEqual(d['removed_sources'],[2])
        self.assertEqual(d['lost_declared_obligations'],[2])
        self.assertEqual(d['outside_registered_grants'],[2])
        t=comp.request(FakeServer(),EXE,self.by['repeat',2],'T',8401)
        self.assertEqual(t['removed_sources'],[2,3,4])
        self.assertIn(3,t['lost_declared_obligations'])
        self.assertLess(t['target_delta_tokens'],0)

    def test_dedup_exact_identity(self):
        def m(i,role,kind,content):
            return dict(id=i,role=role,kind=kind,content=content)
        full=[m(1,'system','plain_text','same'),m(2,'user','plain_text','same'),
              m(3,'user','plain_text','Same'),m(4,'assistant','plain_text','same'),
              m(5,'user','plain_text','same'),m(6,'user','plain_text','same '),
              m(7,'assistant','plain_text','ack'),m(8,'user','plain_text','query')]
        self.assertEqual([m['id'] for m in comp.dedup(full)],[1,3,4,5,6,7,8])

    def test_balanced_orders(self):
        for i in range(4):
            self.assertEqual({order[i] for order in comp.ORDERS},set(comp.ARMS))
        self.assertEqual(len({(a,b) for order in comp.ORDERS for a,b in zip(order,order[1:])}),12)

    def test_campaign(self):
        s=FakeServer()
        for j,name in enumerate(replay.EPISODES):
            for arm in comp.ORDERS[j%4]:
                s.answers.extend(('No.' if f['expected']=='no' else f['expected']) for f in self.fixtures if f['episode']==name)
        r=comp.campaign(s,EXE,dict(fixtures=self.fixtures,settings={'repeats':1}))
        self.assertTrue(r['complete'],r['errors'])
        self.assertFalse(r['quality_gate_pass'])
        self.assertEqual(r['completed_requests'],148)
        self.assertEqual(r['arms']['O']['approved'],10)
        self.assertEqual(r['arms']['O']['obligation_loss_requests'],0)
        self.assertEqual(r['T_actual_O_token_mismatches'],0)
        for a in comp.ARMS:
            self.assertEqual(r['arms'][a]['format_diagnostic_correct'],37)
            self.assertGreater(r['arms'][a]['request_p95_ms'],0)
        self.assertFalse(s.answers)

    def test_partial(self):
        r=comp.campaign(FakeServer('cache'),EXE,dict(fixtures=self.fixtures,settings={'repeats':1}))
        self.assertFalse(r['complete'] or r['quality_gate_pass'])
        self.assertEqual(len(r['errors']),1)
        self.assertNotIn('arms',r)

    def test_registration_mismatch(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            model,engine,manifest=root/'model',root/'engine',root/'manifest'
            model.write_bytes(b'model'); engine.write_bytes(b'engine')
            argv=['run_comparative','--exe',str(EXE),'--model-file',str(model),'--engine-bin',str(engine),
                  '--manifest',str(manifest),'--source-tree','a'*40,'--engine-revision','571d0d540df04f25298d0e159e520d9fc62ed121','--server-config','fake']
            with patch.object(sys,'argv',argv+['--register-only']),patch.object(comp,'Server') as server:
                self.assertEqual(comp.main(),0)
                server.assert_not_called()
            model.write_bytes(b'changed')
            with patch.object(sys,'argv',argv+['--output',str(root/'result')]),patch.object(comp,'Server') as server:
                with self.assertRaises(ContractError): comp.main()
                server.assert_not_called()
            self.assertFalse((root/'result').exists())

    def test_p95(self):
        self.assertEqual(comp.p95(list(range(1,21))),19)
        self.assertEqual(comp.p95([2]),2)


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--exe',type=Path,required=True)
    EXE=p.parse_args().exe.resolve(strict=True)
    unittest.main(argv=['test_comparative'],verbosity=2)
