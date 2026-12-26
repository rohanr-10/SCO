"""Deterministic mock transport; real native planner/gate, not a real tokenizer."""
import argparse
from pathlib import Path
import subprocess
import unittest

import run_projection_adapter as adapter
from run_llama import ContractError

EXE=None


class Fake:
    def __init__(self,bos=False,mutation=None):
        self.bos=bos
        self.mutation=mutation
        self.calls=0

    def call(self,path,payload):
        if path=='/apply-template':
            assert payload['chat_template_kwargs']=={'date_string':adapter.DATE}
            msgs=payload['messages']
            # Independent literal expected wire shape for this restricted family.
            pieces=[]
            for i,m in enumerate(msgs):
                content=m['content']
                if i==0:
                    content='Cutting Knowledge Date: December 2023\nToday Date: 25 Dec 2026\n\n'+content
                pieces.append(f"<|start_header_id|>{m['role']}<|end_header_id|>\n\n{content}<|eot_id|>")
            prompt=(adapter.BOS if self.bos else '')+''.join(pieces)+'<|start_header_id|>assistant<|end_header_id|>\n\n'
            if self.mutation=='date': prompt=prompt.replace('25 Dec 2026','26 Dec 2026')
            if self.mutation=='role': prompt=prompt.replace('user<|end_header_id|>','system<|end_header_id|>',1)
            if self.mutation=='drop': prompt=prompt.replace(adapter.SNAPSHOT,'',1)
            if self.mutation=='extra': prompt+='unexpected'
            return {'prompt':prompt}
        if path=='/tokenize':
            assert payload['add_special'] is False and payload['parse_special'] is True and payload['with_pieces'] is False
            self.calls+=1
            tokens=list(payload['content'].encode('ascii'))
            if self.mutation=='drift' and self.calls==2: tokens[-1]+=1
            if self.mutation=='invalid': tokens[0]=-1
            return {'tokens':tokens}
        raise AssertionError('unexpected endpoint '+path)


class Tests(unittest.TestCase):
    def test_capture(self):
        for bos in (False,True):
            r=adapter.capture(Fake(bos),EXE,{'template_date':adapter.DATE})
            self.assertEqual(r['summary'],dict(cases=4,conditional_candidates=1,no_new_omission=3))
            self.assertEqual(r['completion_requests'],0)
            self.assertFalse(r['actual_cache_authority'])
            self.assertEqual(r['bos_present'],bos)
            gate=r['rows'][0]['gate']
            self.assertEqual(gate['original_reused'],gate['candidate_reused'])
            self.assertGreater(gate['original_new'],gate['candidate_new'])

    def test_tampering(self):
        for mutation in ('date','role','drop','extra','drift','invalid'):
            with self.subTest(mutation=mutation),self.assertRaises(ContractError):
                adapter.capture(Fake(mutation=mutation),EXE,{'template_date':adapter.DATE})

    def test_bos_drift(self):
        s=Fake(); a=adapter.Adapter(s,adapter.DATE); f=adapter.registered_fixture('repeat')
        a.render(f['prior']); s.bos=True
        with self.assertRaises(ContractError): a.render(f['original'])

    def test_native_input(self):
        for data in (b'',b'0 1 2 1 3',b'7169',b'1 -1 1 2 1 3',b'1 1 1 2 1 3 extra',b'1 2147483648 1 2 1 3',b'1'*260000):
            p=subprocess.run([str(EXE),'assess','repeat','a'*64],input=data,capture_output=True,timeout=15)
            self.assertNotEqual(p.returncode,0)

    def test_unsupported_field(self):
        f=adapter.registered_fixture('repeat')['prior']; f[1]['content']='<|eot_id|>'
        with self.assertRaises(ContractError): adapter.wire_prompt(f,adapter.DATE)

    def test_prefix_loss(self):
        f=adapter.registered_fixture('repeat')
        g=adapter.expected_gate(f,[1,2,3,4,5,6],[1,9,6],[1,2,3])
        self.assertFalse(g['conditional_candidate'])
        self.assertEqual(g['candidate_reused'],1)
        self.assertEqual(g['original_reused'],3)
        r=adapter.native_assess(EXE,'repeat','a'*64,[[1,2,3,4,5,6],[1,9,6],[1,2,3]])
        self.assertEqual(r['gate'],g)


if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('--exe',type=Path,required=True); a=p.parse_args()
    EXE=a.exe.resolve(strict=True)
    unittest.main(argv=[__file__],verbosity=2)
