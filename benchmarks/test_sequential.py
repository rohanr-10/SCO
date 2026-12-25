"""Offline protocol tests; simulated completions are not model-quality evidence."""
import argparse
import itertools
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

import run_sequential as seq
import run_replay as replay
from run_llama import ContractError, Server
from test_replay import FakeServer


class WarmServer(FakeServer):
    def __init__(self,mode='normal'):
        super().__init__()
        self.mode_warm=mode
        self.resident=[]
        self.cache_calls=[]

    def call(self,path,payload):
        if path!='/completion':
            return super().call(path,payload)
        tokens=payload['prompt']
        cache=payload['cache_prompt']
        cached=min(seq.common_prefix(tokens,self.resident),len(tokens)-1) if cache else 0
        if self.mode_warm=='eviction' and cache:
            cached=0
        if self.mode_warm=='cold_reuse' and not cache:
            cached=1
        self.cache_calls.append(cache)
        self.resident=tokens+[42,43]
        return dict(model='FAKE',content=self.answers.pop(0) if self.answers else 'SQLite',truncated=False,
                    tokens_evaluated=len(tokens),stop_type='limit' if self.mode_warm=='limit' else 'eos',
                    timings=dict(prompt_n=len(tokens)-cached+(self.mode_warm=='bad_account'),cache_n=cached,
                                 predicted_n=2,prompt_ms=1.0,predicted_ms=1.0))


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.fixtures=replay.corpus(EXE)
        cls.manifest=dict(fixtures=cls.fixtures,settings={'repeats':1})

    def test_bounds_exhaustive(self):
        prompts=[list(s) for n in range(1,5) for s in itertools.product(range(2),repeat=n)]
        prefixes=[[]]+prompts
        count=0
        for prior in prefixes:
            for prompt in prompts:
                for g in range(3):
                    actual=[min(seq.common_prefix(prompt,prior+list(s)),len(prompt)-1)
                            for n in range(g+1) for s in itertools.product(range(2),repeat=n)]
                    self.assertEqual(seq.reuse_bounds(prompt,prior,g),[min(actual),max(actual)])
                    count+=1
        self.assertEqual(count,2790)
        self.assertEqual(seq.reuse_bounds([1,2],None,0),[0,0])

    def test_native_shadow(self):
        cold=seq.shadow(SHADOW,[1,2,3],[1,2],None,0)
        self.assertTrue(cold['prior_prompt_only_native']['permits_candidate'])
        self.assertFalse(cold['actual_cache_authority'])
        warm=seq.shadow(SHADOW,[1,2,3,4],[1,3,4],[1,2,3],0)
        self.assertFalse(warm['prior_prompt_only_native']['permits_candidate'])
        self.assertEqual(warm['conditional_verdict'],'original_no_more_new_tokens_under_assumptions')

    def test_ambiguous_suffix(self):
        r=seq.shadow(SHADOW,[1,2,3,4],[1,2,9],[1,2],1)
        self.assertEqual(r['conditional_verdict'],'ambiguous_suffix')
        self.assertEqual(r['original_new_bounds'],[1,2])
        self.assertEqual(r['candidate_new_bounds'],[1,1])

    def test_native_input_rejected(self):
        for data in (b'',b'2 1 1 1 1 0',b'0 1 -1 1 1 0',b'0 1 1 1 1 1 1',b'1 7169',b'0 1 1 1 1 0 trailing',b'0 1 2147483648 1 1 0',b' '*260000):
            p=subprocess.run([str(SHADOW)],input=data,capture_output=True,timeout=15)
            self.assertNotEqual(p.returncode,0,data[:50])

    def test_campaign(self):
        s=WarmServer()
        for j,name in enumerate(replay.EPISODES):
            for arm in (('F','O') if j%2==0 else ('O','F')):
                s.answers.extend('No.' if f['expected']=='no' else f['expected'] for f in self.fixtures if f['episode']==name)
        r=seq.campaign(s,EXE,SHADOW,self.manifest)
        self.assertTrue(r['complete'],r['errors'])
        self.assertFalse(r['quality_gate_pass'])
        self.assertTrue(r['cache_observation_gate_pass'])
        self.assertFalse(r['live_cache_aware_qualified'])
        self.assertEqual(r['completed_requests'],74)
        self.assertEqual(s.cache_calls.count(False),24)
        self.assertEqual(s.cache_calls.count(True),50)
        self.assertEqual(r['arms']['O']['approved'],10)
        self.assertEqual(sum(r['shadow_counts'].values()),10)
        for a in ('F','O'):
            self.assertEqual(r['arms'][a]['format_diagnostic_correct'],37)
            self.assertEqual(r['arms'][a]['warm_requests'],25)
            self.assertEqual(r['arms'][a]['by_cache_request']['prime']['requests'],12)
            self.assertGreater(r['arms'][a]['warm_reuse_requests'],0)
        self.assertFalse(s.answers)

    def test_eviction_observation(self):
        r=seq.campaign(WarmServer('eviction'),EXE,SHADOW,self.manifest)
        self.assertTrue(r['complete'],r['errors'])
        self.assertFalse(r['cache_observation_gate_pass'])
        self.assertGreater(r['arms']['O']['conditional_inconsistent'],0)
        self.assertFalse(r['live_cache_aware_qualified'])

    def test_invalid_response_stops(self):
        for mode in ('cold_reuse','bad_account','limit'):
            r=seq.campaign(WarmServer(mode),EXE,SHADOW,self.manifest)
            self.assertFalse(r['complete'] or r['quality_gate_pass'] or r['cache_observation_gate_pass'])
            self.assertEqual(len(r['errors']),1)
            self.assertNotIn('arms',r)

    def test_model_identity(self):
        with self.assertRaises(ContractError):
            seq.complete(WarmServer(),[1,2],'SQLite',8401,Path('other').resolve(),False)

    @staticmethod
    def observed_contract(model):
        # Relevant fields from the real pinned server response (2026-12-25).
        # Local model path is substituted; PowerShell's array wrapper is not wire JSON.
        props=dict(total_slots=1,default_generation_settings=dict(n_ctx=8192,params={'speculative.types':'none'}),
                   model_path=str(model),build_info='b10068-571d0d540',endpoint_slots=True,is_sleeping=False)
        slots=[dict(id=0,n_ctx=8192,speculative=False,is_processing=False)]
        return props,slots

    def test_preflight(self):
        model=Path('model').resolve()
        props,slots=self.observed_contract(model)
        server=Mock()
        server.call.side_effect=[{'status':'ok'},props,slots]
        result=seq.preflight(server,model)
        self.assertEqual(result['total_slots'],1)
        self.assertFalse(result['actual_cache_authority'])
        self.assertTrue(result['slot_idle_at_preflight'])
        self.assertEqual([c.args for c in server.call.call_args_list],[('/health',),('/props',),('/slots',)])
        for bad in (dict(props,total_slots=2),dict(props,total_slots=True),dict(props,model_path='different'),
                    dict(props,build_info='b10068-123456789'),dict(props,build_info=None),
                    dict(props,endpoint_slots=False),dict(props,is_sleeping=True),
                    dict(props,default_generation_settings=dict(n_ctx=8192,speculative=False)),
                    dict(props,default_generation_settings=dict(n_ctx=8192,params={})),
                    dict(props,default_generation_settings=dict(n_ctx=8192,params={'speculative.types':False})),
                    dict(props,default_generation_settings=dict(n_ctx=8192,params={'speculative.types':'draft'})),
                    dict(props,default_generation_settings=dict(n_ctx=8192,params={'speculative.types':'none'},speculative=True)),
                    dict(props,default_generation_settings=dict(n_ctx=4096,params={'speculative.types':'none'}))):
            with self.subTest(bad=bad):
                server=Mock()
                server.call.side_effect=[{'status':'ok'},bad,slots]
                with self.assertRaises(ContractError): seq.preflight(server,model)
                self.assertEqual(server.call.call_count,2)

    def test_slot_rejections(self):
        model=Path('model').resolve()
        props,slots=self.observed_contract(model)
        for bad in ({'value':slots,'Count':1},[],slots+slots,[None],[{}],
                    [dict(slots[0],id=False)],[dict(slots[0],id=1)],
                    [dict(slots[0],n_ctx=4096)],[dict(slots[0],speculative=True)],
                    [dict(slots[0],speculative=0)],[dict(slots[0],is_processing=True)],
                    [dict(slots[0],is_processing=None)]):
            with self.subTest(bad=bad):
                server=Mock()
                server.call.side_effect=[{'status':'ok'},props,bad]
                with self.assertRaises(ContractError): seq.preflight(server,model)

    def test_wire_contract(self):
        model=Path('model').resolve()
        props,slots=self.observed_contract(model)
        # Exercise the actual JSON/HTTP transport, not just preflight with a fake Server.
        with patch('run_llama.http.client.HTTPConnection') as connection:
            conn=connection.return_value
            responses=[]
            for value in ({'status':'ok'},props,slots):
                response=Mock(status=200)
                response.read.return_value=json.dumps(value).encode('utf-8')
                responses.append(response)
            conn.getresponse.side_effect=responses
            result=seq.preflight(Server(8087,5),model)
            self.assertEqual(result['speculative_types'],'none')
            self.assertEqual(conn.close.call_count,3)
            self.assertEqual([c.args[:2] for c in conn.request.call_args_list],
                             [('GET','/health'),('GET','/props'),('GET','/slots')])
            self.assertEqual(connection.call_args.args,('127.0.0.1',8087))
        for path,payload,value in (('/props',None,slots),('/completion',{},slots),
                                   ('/slots',None,{'value':slots,'Count':1}),('/slots',{},slots)):
            with self.subTest(path=path,payload=payload),patch('run_llama.http.client.HTTPConnection') as connection:
                response=connection.return_value.getresponse.return_value
                response.status=200
                response.read.return_value=json.dumps(value).encode('utf-8')
                with self.assertRaises(ContractError): Server(8087,5).call(path,payload)
                connection.return_value.close.assert_called_once()

    def test_preflight_failure_report(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            model,engine,manifest,output=(root/n for n in ('model','engine','manifest','result'))
            model.write_bytes(b'model');engine.write_bytes(b'engine')
            argv=['run_sequential','--exe',str(EXE),'--shadow-exe',str(SHADOW),'--model-file',str(model),'--engine-bin',str(engine),
                  '--manifest',str(manifest),'--source-tree','a'*40,'--engine-revision','571d0d540df04f25298d0e159e520d9fc62ed121','--server-config','fake']
            with patch.object(sys,'argv',argv+['--register-only']),patch.object(seq,'Server') as server:
                self.assertEqual(seq.main(),0)
                server.assert_not_called()
            with patch.object(sys,'argv',argv+['--output',str(output)]),patch.object(seq,'Server') as server,patch.object(seq,'campaign') as campaign:
                server.return_value.call.side_effect=[{'status':'ok'},{}]
                self.assertEqual(seq.main(),1)
                campaign.assert_not_called()
            result=json.loads(output.read_bytes())
            self.assertEqual(result['completed_requests'],0)
            self.assertEqual(result['planned_requests'],148)
            self.assertFalse(result['complete'] or result['quality_gate_pass'] or result['cache_observation_gate_pass'])
            self.assertEqual(result['errors'][0]['stage'],'preflight')
            self.assertIsNone(result['observed_server'])

    def test_registration_mismatch_before_network(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            model,engine,manifest=root/'model',root/'engine',root/'manifest'
            model.write_bytes(b'model');engine.write_bytes(b'engine')
            argv=['run_sequential','--exe',str(EXE),'--shadow-exe',str(SHADOW),'--model-file',str(model),'--engine-bin',str(engine),
                  '--manifest',str(manifest),'--source-tree','a'*40,'--engine-revision','571d0d540df04f25298d0e159e520d9fc62ed121','--server-config','fake']
            with patch.object(sys,'argv',argv+['--register-only']),patch.object(seq,'Server') as server:
                self.assertEqual(seq.main(),0)
                server.assert_not_called()
                with self.assertRaises(FileExistsError): seq.main()
            engine.write_bytes(b'changed')
            with patch.object(sys,'argv',argv+['--output',str(root/'result')]),patch.object(seq,'Server') as server:
                with self.assertRaises(ContractError): seq.main()
                server.assert_not_called()
            self.assertFalse((root/'result').exists())


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--exe',type=Path,required=True)
    p.add_argument('--shadow-exe',type=Path,required=True)
    args=p.parse_args()
    EXE,SHADOW=args.exe.resolve(strict=True),args.shadow_exe.resolve(strict=True)
    unittest.main(argv=['test_sequential'],verbosity=2)
