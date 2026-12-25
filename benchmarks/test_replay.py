"""Offline replay tests. Fake transport is not model evidence."""
import argparse
from pathlib import Path
import tempfile
import sys
import unittest
from unittest.mock import patch

import run_replay as replay
from run_llama import ContractError, native


class FakeServer:
    def __init__(self, mode='normal'):
        self.mode = mode
        self.render_count = 0
        self.calls = []
        self.answers = []

    def call(self, path, payload):
        if path == '/apply-template':
            self.render_count += 1
            messages = payload['messages'][:]
            if self.mode == 'drop_candidate' and self.render_count == 2:
                messages.pop(0)
            if self.mode == 'reorder':
                messages.reverse()
            if self.mode == 'duplicate':
                messages.append(messages[-1])
            return {'prompt': '\n'.join(m['role']+':\n'+m['content'] for m in messages)}
        if path == '/tokenize':
            tokens = list(payload['content'].encode('utf-8'))
            if self.mode == 'bool_token':
                tokens[0] = True
            if self.mode == 'constant_count':
                tokens = [1,2,3]
            return {'tokens': tokens}
        if path == '/completion':
            assert payload['cache_prompt'] is False and payload['n_predict']==128
            tokens = payload['prompt']
            self.calls.append(tokens)
            return {'model': 'FAKE', 'content': self.answers.pop(0) if self.answers else 'SQLite',
                    'truncated': self.mode=='truncated', 'tokens_evaluated': len(tokens),
                    'timings': {'prompt_ms': 1.0, 'predicted_ms': 1.0,
                                'prompt_n': len(tokens)-(1 if self.mode=='cache' else 0),
                                'predicted_n': 128 if self.mode=='budget' else 1,
                                'cache_n': 1 if self.mode=='cache' else 0}}
        raise AssertionError(path)


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rows = replay.corpus(EXE)
        cls.repeat = next(r for r in cls.rows if r['episode']=='repeat' and r['checkpoint']==2)

    def test_registry_and_partition(self):
        self.assertEqual(len(self.rows),18)
        self.assertEqual(sum(bool(r['grants']) for r in self.rows),3)
        self.assertEqual(sum(len(r['grants']) for r in self.rows),3)
        for row in self.rows:
            with self.subTest(episode=row['episode'],checkpoint=row['checkpoint']):
                self.assertEqual(native(EXE,'assess',row['episode'],row['checkpoint'],100,50)['approved'],bool(row['grants']))
                self.assertEqual(native(EXE,'assess',row['episode'],row['checkpoint'],100,100)['messages'],row['original'])
        self.assertEqual(replay.digest(self.rows),replay.digest(replay.corpus(EXE)))

    def test_actual_native_gate(self):
        s=FakeServer()
        a=replay.request(s,EXE,self.repeat,'F',8401)
        b=replay.request(s,EXE,self.repeat,'O',8401)
        self.assertTrue(a['exact_match'] and b['exact_match'] and b['approved'])
        self.assertLess(b['tokens'],a['tokens'])
        self.assertEqual(len(s.calls),2)
        self.assertGreater(b['total_request_ms'],b['completion_wall_ms'])

    def test_fallback(self):
        for mode in ('drop_candidate','constant_count'):
            s=FakeServer(mode)
            row=replay.request(s,EXE,self.repeat,'O',8401)
            self.assertFalse(row['approved'])
            self.assertEqual(row['tokens'],row['original_tokens'])
            self.assertEqual(len(s.calls),1)

    def test_no_grants(self):
        r=next(r for r in self.rows if r['episode']=='history' and r['checkpoint']==2)
        s=FakeServer()
        out=replay.request(s,EXE,r,'O',8401)
        self.assertFalse(out['approved'])
        self.assertEqual(s.render_count,1)
        self.assertEqual(out['tokens'],out['original_tokens'])

    def test_fail_closed_protocol(self):
        for mode in ('reorder','duplicate','bool_token','cache','truncated','budget'):
            with self.subTest(mode=mode), self.assertRaises(ContractError):
                replay.request(FakeServer(mode),EXE,self.repeat,'O',8401)

    def test_gate_tamper(self):
        original=replay.native
        def altered(exe,*args):
            out=original(exe,*args)
            if args[0]=='assess':
                out['messages'][0]['content']='altered'
            return out
        s=FakeServer()
        with patch.object(replay,'native',altered),self.assertRaises(ContractError):
            replay.request(s,EXE,self.repeat,'O',8401)
        self.assertEqual(s.calls,[])

    def test_campaign_paired_counts(self):
        s=FakeServer()
        # Build answers in registered deterministic order, not from prompt.
        for j,name in enumerate(replay.EPISODES):
            for _ in range(2):
                s.answers.extend(r['expected'] for r in self.rows if r['episode']==name)
        report=replay.campaign(s,EXE,{'settings':{'repeats':1},'fixtures':self.rows})
        self.assertTrue(report['complete'] and report['quality_gate_pass'])
        self.assertEqual(report['completed_requests'],36)
        self.assertEqual(report['paired']['approved'],3)
        self.assertEqual(report['paired']['both_correct'],18)
        self.assertEqual(len(report['episode_trajectories']),6)
        self.assertFalse(s.answers)

    def test_partial_campaign(self):
        r=replay.campaign(FakeServer('cache'),EXE,{'settings':{'repeats':1},'fixtures':self.rows})
        self.assertFalse(r['complete'] or r['quality_gate_pass'])
        self.assertEqual(r['planned_requests'],36)
        self.assertEqual(len(r['errors']),1)

    def test_registration_mismatch_before_network(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            model=root/'model.gguf'
            engine=root/'server.exe'
            model.write_bytes(b'model fixture')
            engine.write_bytes(b'engine fixture')
            manifest=root/'manifest.json'
            args=['run_replay','--exe',str(EXE),'--model-file',str(model),'--engine-bin',str(engine),
                  '--source-tree','a'*40,'--engine-revision','571d0d540df04f25298d0e159e520d9fc62ed121',
                  '--server-config','fake server','--manifest',str(manifest)]
            with patch.object(sys,'argv',args+['--register-only']),patch.object(replay,'Server') as server:
                self.assertEqual(replay.main(),0)
                server.assert_not_called()
            model.write_bytes(b'changed model')
            with patch.object(sys,'argv',args+['--output',str(root/'out.json')]),patch.object(replay,'Server') as server:
                with self.assertRaises(ContractError):
                    replay.main()
                server.assert_not_called()
            self.assertFalse((root/'out.json').exists())

    def test_reported_model_identity(self):
        s=FakeServer()
        with self.assertRaises(ContractError):
            replay.request(s,EXE,self.repeat,'F',8401,Path('different-model').resolve())

    def test_no_overwrite(self):
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/'result.json'
            replay.write_new(path,{'test':1})
            with self.assertRaises(FileExistsError):
                replay.write_new(path,{'test':2})
            self.assertIn('1',path.read_text())


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--exe',required=True,type=Path)
    EXE=p.parse_args().exe.resolve(strict=True)
    unittest.main(argv=['test_replay'],verbosity=2)
