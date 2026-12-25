"""Authored subset contracts and conditional prefix/trajectory oracles, no real model."""
import argparse
import copy
import itertools
from pathlib import Path
import random
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import run_prefix as pf
import run_replay as replay
import run_sequential as seq
import run_trajectory as tr
from run_cache import common_prefix
from run_llama import ContractError, native
from test_replay import FakeServer
import test_trajectory as trajectory_tests


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        trajectory_tests.EXE=EXE
        trajectory_tests.Tests.setUpClass()
        cls.manifest=trajectory_tests.Tests.manifest
        cls.catalog=trajectory_tests.Tests.catalog
        cls.report=trajectory_tests.Tests.report
        cls.fixture=next(f for f in cls.manifest['fixtures'] if f['episode']=='event_plan' and f['checkpoint']==0)

    def test_registry_and_subsets(self):
        self.assertEqual(replay.digest(replay.corpus(EXE)),tr.CORPUS)
        count=proper=0
        for f in self.manifest['fixtures']:
            for mask in pf.masks(f):
                grants,messages=pf.verify_subset(EXE,f,mask)
                gate=native(EXE,'assess_subset',f['episode'],f['checkpoint'],mask,100,50)
                self.assertEqual(gate,dict(approved=True,messages=messages))
                self.assertEqual(native(EXE,'assess_subset',f['episode'],f['checkpoint'],mask,100,100),
                                 dict(approved=False,messages=f['original']))
                count+=1;proper+=len(grants)<len(f['grants'])
        self.assertEqual((count,proper),(14,4))

    def test_invalid_masks(self):
        for name,i,mask in [('event_plan',0,0),('event_plan',0,4),('event_plan',0,-1),('event_plan',0,1048577),('ordinary',0,1),('event_plan',3,1)]:
            for command,args in [('emit_subset',()),('assess_subset',(100,50))]:
                with self.assertRaises(subprocess.CalledProcessError):
                    native(EXE,command,name,i,mask,*args)
        for mask in (0,4,True):
            with self.assertRaises(ContractError):
                pf.verify_subset(EXE,self.fixture,mask)
        with self.assertRaises(ContractError):
            pf.masks(dict(grants=[None]*5))

    def test_metadata_tampering(self):
        row=native(EXE,'emit_subset','event_plan',0,1)
        for key,value in [('pins',[]),('grants',[]),('candidate',[]),('revision',0),('dependencies',[[1,2]])]:
            tampered=dict(row,**{key:value})
            with patch.object(pf,'native',return_value=tampered),self.assertRaises(ContractError):
                pf.verify_subset(EXE,self.fixture,1)

    def test_capture(self):
        server=FakeServer()
        rows=pf.capture(server,EXE,self.manifest,self.catalog['rows'])
        self.assertEqual(server.render_count,51)
        self.assertFalse(server.calls)
        result=pf.evaluate(rows)
        self.assertEqual(result['counts']['subsets_evaluated'],14)
        self.assertEqual(result['counts']['proper_subsets'],4)
        self.assertEqual(result['counts']['admitted_subsets'],14)
        old=tr.analyze(self.manifest,self.catalog,self.report)
        for bound in ('lower','upper'):
            k='new_tokens_'+bound
            self.assertEqual(result['policies']['all_grants_'+bound][k],old['policies']['oracle_'+bound][k])
            self.assertLessEqual(result['policies']['expanded_'+bound][k],old['policies']['oracle_'+bound][k])

    def test_capture_mismatch(self):
        for mode in ('reorder','constant_count','bool_token'):
            with self.assertRaises(ContractError):
                pf.capture(FakeServer(mode),EXE,self.manifest,self.catalog['rows'])
        for arm,i in [('F',0),('O',1)]:
            rows=copy.deepcopy(self.catalog['rows']); rows[i]['choices'][arm][0]+=1
            with self.assertRaises(ContractError):
                pf.capture(FakeServer(),EXE,self.manifest,rows)

    def test_template_date_validation(self):
        for value in ('25 Dec 2026','29 Feb 2024','01 Jan 2027'):
            self.assertEqual(pf.validate_template_date(value),value)
        for value in (None,True,'','2026-12-25','25 dec 2026','31 Apr 2026','29 Feb 2026','00 Jan 2026','1 Jan 2026','01 Jan 0000','25 Dec 2026\n'):
            with self.assertRaises(ContractError):pf.validate_template_date(value)

    def test_template_date_wire(self):
        class Recorder:
            def __init__(self):self.calls=[]
            def call(self,path,payload):
                self.calls.append((path,copy.deepcopy(payload)))
                return {'ok':True}
        raw=Recorder();server=pf.DatePinnedServer(raw,'25 Dec 2026')
        payload={'messages':[{'role':'user','content':'test'}]}
        original=copy.deepcopy(payload)
        self.assertEqual(server.call('/apply-template',payload),{'ok':True})
        self.assertEqual(payload,original)
        self.assertEqual(raw.calls[-1],('/apply-template',dict(original,chat_template_kwargs={'date_string':'25 Dec 2026'})))
        for path,body in (('/health',None),('/tokenize',{'content':'test'})):
            server.call(path,body)
            self.assertEqual(raw.calls[-1],(path,body))
        with self.assertRaises(ContractError):server.call('/apply-template',dict(payload,chat_template_kwargs={}))

    def test_date_sensitive_recapture(self):
        class DateFake(FakeServer):
            def __init__(self,ignore=False):
                super().__init__();self.ignore=ignore
            def call(self,path,payload):
                result=super().call(path,payload)
                if path=='/apply-template':
                    value='26 Dec 2026' if self.ignore else payload.get('chat_template_kwargs',{}).get('date_string','26 Dec 2026')
                    result['prompt']='Today Date: '+value+'\n'+result['prompt']
                return result
        old=tr.capture(pf.DatePinnedServer(DateFake(),'25 Dec 2026'),EXE,self.manifest)
        for server in (DateFake(),pf.DatePinnedServer(DateFake(),'26 Dec 2026'),pf.DatePinnedServer(DateFake(True),'25 Dec 2026')):
            with self.assertRaisesRegex(ContractError,'recaptured original token mismatch'):
                pf.capture(server,EXE,self.manifest,old)
        raw=DateFake();rows=pf.capture(pf.DatePinnedServer(raw,'25 Dec 2026'),EXE,self.manifest,old)
        self.assertEqual(raw.render_count,51)
        self.assertFalse(raw.calls)
        self.assertEqual(pf.evaluate(rows)['counts']['admitted_subsets'],14)

    def test_prefix_sufficient_exhaustive(self):
        # Every certified pair must dominate for all generated suffixes in this
        # finite alphabet, including zero-length suffix and final-token cap.
        arrays=[list(s) for n in range(1,5) for s in itertools.product(range(2),repeat=n)]
        suffixes=[list(s) for n in range(3) for s in itertools.product(range(2),repeat=n)]
        checked=0
        for f in arrays:
            for q in arrays:
                if len(q)>=len(f):continue
                for prior in arrays:
                    if pf.prefix_safe(f,q,prior,2):
                        for suffix in suffixes:
                            r=prior+suffix
                            self.assertGreaterEqual(min(common_prefix(q,r),len(q)-1),min(common_prefix(f,r),len(f)-1))
                            checked+=1
        self.assertGreater(checked,10000)
        self.assertTrue(pf.prefix_safe([1,2,3,4],[1,2,4],None,2))
        self.assertFalse(pf.prefix_safe([1,2,3,4],[1,3,4],[1,2,3],2))

    def test_oracle_exhaustive(self):
        rng=random.Random(849)
        count=0
        for _ in range(1000):
            steps=[]
            for _ in range(rng.randint(1,6)):
                f=[rng.randrange(3) for _ in range(rng.randint(2,7))]
                c={'F':f}
                for j in range(rng.randrange(4)):
                    c['S'+str(j+1)]=[rng.randrange(3) for _ in range(rng.randint(1,len(f)-1))]
                steps.append(c)
            g=rng.randrange(4)
            for b in (0,1):
                brute=min((tr.path_cost(steps,p,g)[b],sum(a!='F' for a in p),p) for p in itertools.product(*(tuple(c) for c in steps)))
                got=pf.optimum(steps,g,b)
                self.assertEqual((tr.path_cost(steps,got,g)[b],sum(a!='F' for a in got),got),brute)
                count+=1
        self.assertEqual(count,2000)

    def test_extra_candidate_useful(self):
        steps=[{'F':[1,2,3,4,5],'S1':[1,2,3,5],'S3':[1,5]},
               {'F':[1,2,3,4,5,6,7],'S1':[1,2,3,5,6,7]}]
        # Keep S1 stable across both turns. All-grant choice S3 then F loses prefix.
        self.assertEqual(pf.optimum(steps,0,1),('S1','S1'))
        self.assertEqual(tr.path_cost(steps,pf.optimum(steps,0,1),0),(6,6))
        self.assertEqual(pf.optimum([{'F':steps[0]['F'],'S3':steps[0]['S3']},{'F':steps[1]['F']}],0,1),('F','F'))

    def test_online_no_future(self):
        steps=[{'F':[1,2,3,4],'S1':[1,2,4]}, {'F':[1,2,3,4,5,6],'S1':[1,2,4,5,6]}, {'F':[1,2,3,4,5,6,7]}]
        for n in range(1,len(steps)+1):
            self.assertEqual(pf.online(steps,2)[:n],pf.online(steps[:n],2))

    def test_invalid_paths(self):
        for steps in ([],[{'S1':[1]}],[{'F':[True]}],[{'F':[1,2],'S16':[1]}], [{'F':[1],'S1':[1]}],[{'F':[1,-1]}],[{'F':[1]*7169}],[{'F':[1]}]*257):
            with self.assertRaises(ContractError):pf.optimum(steps,0,1)
        for g in (-1,True,129):
            with self.assertRaises(ContractError):pf.optimum([{'F':[1]}],g,1)

    def test_cli_registration(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp); model=root/'model';engine=root/'engine'
            model.write_bytes(b'model');engine.write_bytes(b'engine')
            args=SimpleNamespace(source_tree=tr.BASE_TREE,engine_revision=tr.ENGINE,server_config='fake',port=8087,timeout=300,repeats=2)
            m=seq.register(args,EXE,EXE,model,engine)
            report=dict(self.report,manifest_sha256=replay.digest(m))
            properties={'actual_cache_authority':False}
            catalog=dict(self.catalog,manifest_sha256=replay.digest(m),observed_server=properties)
            for name,obj in [('m',m),('r',report),('c',catalog)]:replay.write_new(root/name,obj)
            argv=['run_prefix.py','--manifest',str(root/'m'),'--historical-report',str(root/'r'),'--catalog',str(root/'c'),'--output',str(root/'o'),
                  '--template-date','25 Dec 2026','--exe',str(EXE),'--historical-exe',str(EXE),'--shadow-exe',str(EXE),'--model-file',str(model),'--engine-bin',str(engine)]
            s=FakeServer()
            with patch.object(sys,'argv',argv),patch.object(pf,'Server',return_value=s),patch.object(seq,'preflight',return_value=properties):
                self.assertEqual(pf.main(),0)
            r=tr.read(root/'o');self.assertEqual(r['template_rendering'],dict(chat_template_kwargs={'date_string':'25 Dec 2026'},historical_token_identity_verified=True));self.assertEqual(r['completion_requests'],0);self.assertFalse(r['live_cache_aware_qualified']);self.assertFalse(s.calls)
            (root/'o').unlink();model.write_bytes(b'wrong')
            with patch.object(sys,'argv',argv),patch.object(pf,'Server',side_effect=AssertionError('network')),self.assertRaises(ContractError):pf.main()
            self.assertFalse((root/'o').exists())


if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--exe',type=Path,required=True)
    args,rest=parser.parse_known_args();EXE=args.exe.resolve(strict=True)
    unittest.main(argv=[sys.argv[0],*rest],verbosity=2)
