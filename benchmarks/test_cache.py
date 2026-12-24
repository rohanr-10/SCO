"""Simulated cache protocol tests; no inference or performance evidence."""
import argparse
from pathlib import Path
import unittest

import run_cache as cache
import run_llama as base
from test_runner import FakeServer


class CacheServer(FakeServer):
    def __init__(self, mode='normal'):
        super().__init__(mode)
        self.previous = []
        self.requests = []

    def call(self, path, payload=None):
        if path != '/completion':
            return super().call(path, payload)
        tokens = payload['prompt']
        self.requests.append((payload['cache_prompt'], tokens))
        reused = min(len(tokens)-1, cache.common_prefix(self.previous, tokens)) if payload['cache_prompt'] else 0
        if self.mode == 'no_reuse':
            reused = 0
        if self.mode == 'prime_reuse' and not payload['cache_prompt']:
            reused = 1
        self.previous = tokens[:]
        reply = {'content': '8' if b'How many times' in bytes(tokens) else 'SQLite',
                 'model': 'FAKE', 'tokens_evaluated': len(tokens), 'truncated': False,
                 'timings': {'prompt_n': len(tokens)-reused, 'cache_n': reused,
                             'predicted_n': 1, 'prompt_ms': 1.0, 'predicted_ms': 1.0}}
        if self.mode == 'bad_count':
            reply['timings']['prompt_n'] += 1
        if self.mode == 'missing_cache':
            del reply['timings']['cache_n']
        if self.mode == 'wrong_answer' and payload['cache_prompt']:
            reply['content'] = 'wrong'
        return reply


class Tests(unittest.TestCase):
    def test_paths(self):
        for name in base.CASES:
            with self.subTest(name=name):
                s = CacheServer()
                row, original, candidate = cache.prepare(s, EXE, name, False)
                cache.run_case(s, row, original, candidate, 2)
                self.assertTrue(row['quality_pass'])
                self.assertTrue(row['warm_reuse_observed'])
                expected = ['full_to_full'] if name == 'historical' else ['full_to_full', 'reduced_to_reduced', 'full_to_reduced']
                self.assertEqual([p['path'] for p in row['pairs']], expected + expected[::-1])
                self.assertEqual([x[0] for x in s.requests], [False, True] * (len(expected)*2))
                for p, (prime, measured) in zip(row['pairs'], zip(s.requests[::2], s.requests[1::2])):
                    self.assertEqual(prime[1], candidate if p['path'] == 'reduced_to_reduced' else original)
                    self.assertEqual(measured[1], original if p['path'] == 'full_to_full' else candidate)

    def test_cache_absent(self):
        s = CacheServer('no_reuse')
        row, a, b = cache.prepare(s, EXE, 'repeat8', False)
        cache.run_case(s, row, a, b, 1)
        self.assertFalse(row['warm_reuse_observed'])
        self.assertTrue(row['quality_pass'])

    def test_bad_counts(self):
        for mode in ('bad_count', 'missing_cache', 'prime_reuse'):
            with self.subTest(mode=mode):
                s = CacheServer(mode)
                row, a, b = cache.prepare(s, EXE, 'repeat8', False)
                with self.assertRaises(base.ContractError):
                    cache.run_case(s, row, a, b, 1)
                self.assertEqual(len(s.requests), 1)

    def test_quality(self):
        s = CacheServer('wrong_answer')
        row, a, b = cache.prepare(s, EXE, 'repeat8', False)
        cache.run_case(s, row, a, b, 1)
        self.assertFalse(row['quality_pass'])
        self.assertTrue(row['warm_reuse_observed'])

    def test_template_failure(self):
        s = CacheServer('drop_candidate')
        with self.assertRaises(base.ContractError):
            cache.prepare(s, EXE, 'repeat8', False)
        self.assertEqual(s.requests, [])

    def test_prefix(self):
        self.assertEqual(cache.common_prefix([1,2,3],[1,2,4]), 2)
        self.assertEqual(cache.common_prefix([1],[1,2]), 1)
        self.assertEqual(cache.common_prefix([], [1]), 0)


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('--exe', required=True, type=Path)
    EXE = p.parse_args().exe.resolve(strict=True)
    unittest.main(argv=['test_cache'], verbosity=2)
