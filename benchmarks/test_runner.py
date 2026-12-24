"""Offline protocol/fixture checks. FakeServer is not an inference backend."""
import argparse
from pathlib import Path
import unittest

import run_llama as bench


class FakeServer:
    def __init__(self, mode='normal'):
        self.mode = mode
        self.render_count = 0
        self.calls = []

    def call(self, path, payload=None):
        if path == '/apply-template':
            self.render_count += 1
            texts = [m['content'] for m in payload['messages']]
            if self.mode == 'drop_candidate' and self.render_count == 2:
                texts.pop(0)
            return {'prompt': '\n'.join(texts)}
        if path == '/tokenize':
            tokens = list(payload['content'].encode('utf-8'))
            if self.mode == 'bad_tokens':
                tokens[0] = True
            if self.mode == 'constant_count':
                tokens = [1, 2, 3]
            return {'tokens': tokens}
        if path == '/completion':
            assert payload['cache_prompt'] is False and payload['stream'] is False
            tokens = payload['prompt']
            self.calls.append(tokens)
            answer = '8' if b'How many times' in bytes(tokens) else 'SQLite'
            return {'content': answer, 'model': 'FAKE-NOT-A-MODEL',
                    'tokens_evaluated': len(tokens) + (1 if self.mode == 'bad_count' else 0),
                    'truncated': self.mode == 'truncated',
                    'timings': {'prompt_n': len(tokens), 'predicted_n': 1,
                                'prompt_ms': 1.0, 'predicted_ms': 1.0, 'cache_n': 0}}
        raise AssertionError(path)


class Tests(unittest.TestCase):
    def test_fixture_contract(self):
        for case, sizes in {'repeat8': (9, 4, 5), 'repeat32': (33, 4, 29),
                            'replacement': (5, 4, 1), 'historical': (9, 9, 0)}.items():
            with self.subTest(case=case):
                r = bench.native(EXE, 'emit', case)
                self.assertEqual((len(r['original']), len(r['candidate']), r['omissions']), sizes)
                self.assertEqual(r['candidate'][-1], r['original'][-1])

    def test_paired_cases(self):
        for case in bench.CASES:
            with self.subTest(case=case):
                s = FakeServer()
                r = bench.run_case(s, EXE, case, 2, False)
                if case == 'historical':
                    self.assertEqual(r['status'], 'original_only')
                    self.assertEqual(len(s.calls), 2)
                else:
                    self.assertEqual(r['status'], 'approved')
                    self.assertGreater(r['token_reduction_pct'], 0)
                    self.assertEqual([x['variant'] for x in r['runs']], ['original', 'candidate', 'candidate', 'original'])
                    self.assertEqual(r['candidate_exact_matches'], 2)
                self.assertEqual(r['original_exact_matches'], 2)

    def test_template_rejection(self):
        s = FakeServer('drop_candidate')
        r = bench.run_case(s, EXE, 'repeat8', 1, False)
        self.assertEqual(r['status'], 'candidate_template_or_tokenizer_rejected')
        self.assertEqual(len(s.calls), 1)
        self.assertEqual(r['runs'][0]['variant'], 'original')

    def test_no_savings(self):
        s = FakeServer('constant_count')
        r = bench.run_case(s, EXE, 'repeat8', 1, False)
        self.assertEqual(r['status'], 'original_only')
        self.assertEqual(len(s.calls), 1)

    def test_invalid_token_types(self):
        s = FakeServer('bad_tokens')
        with self.assertRaises(bench.ContractError):
            bench.run_case(s, EXE, 'repeat8', 1, False)
        self.assertEqual(s.calls, [])

    def test_invalid_engine_counts(self):
        s = FakeServer('bad_count')
        with self.assertRaises(bench.ContractError):
            bench.run_case(s, EXE, 'repeat8', 1, False)
        self.assertEqual(len(s.calls), 1)

    def test_truncation(self):
        s = FakeServer('truncated')
        with self.assertRaises(bench.ContractError):
            bench.run_case(s, EXE, 'repeat8', 1, False)
        self.assertEqual(len(s.calls), 1)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--exe', required=True, type=Path)
    args = parser.parse_args()
    EXE = args.exe.resolve(strict=True)
    unittest.main(argv=['test_runner'], verbosity=2)
