"""Controlled same-prompt cache and full-to-candidate transition diagnostic."""
import argparse
from datetime import datetime, timezone
import http.client
import json
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import time

import run_llama as base


def prepare(server, exe, name, add_special):
    started = time.perf_counter_ns()
    fixture = base.native(exe, 'emit', name)
    base.require(fixture.get('case') == name and isinstance(fixture.get('expected'), str), 'invalid fixture')
    original, original_ms = base.render(server, fixture['original'], add_special)
    candidate, candidate_ms = base.render(server, fixture['candidate'], add_special)
    gate = base.native(exe, 'assess', name, len(original), len(candidate))
    approved = gate.get('approved')
    base.require(type(approved) is bool and base.duration(gate.get('verify_us')), 'invalid gate')
    base.require(gate.get('messages') == fixture['candidate' if approved else 'original'], 'gate output mismatch')
    base.require(approved == (name != 'historical' and len(candidate) < len(original)), 'unexpected gate decision')
    base.require(name != 'historical' or candidate == original, 'historical tokens changed')
    row = {'case': name, 'expected': fixture['expected'], 'approved': approved,
           'original_tokens': len(original), 'candidate_tokens': len(candidate),
           'original_render_tokenize_ms': original_ms, 'candidate_render_tokenize_ms': candidate_ms,
           'fixture_prepare_wall_ms': (time.perf_counter_ns()-started)/1e6, 'pairs': []}
    return row, original, candidate if approved else None


def checked_completion(server, tokens, expected, cache, seed):
    r = base.complete(server, tokens, expected, cache, seed)
    cached, processed = r['reported_cache_n'], r['evaluated_prompt_n']
    base.require(base.integer(cached) and cached + processed == len(tokens),
                 f'cache accounting mismatch: cached={cached}, processed={processed}, total={len(tokens)}')
    base.require(cache or cached == 0, 'cache-disabled prime reused tokens')
    return r


def common_prefix(a, b):
    return next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))


def run_case(server, row, original, candidate, repeats):
    # Each measured request immediately follows its own cache-disabled prime.
    # No assumption of a physically cold machine or that cached logits are identical.
    paths = [('full_to_full', original, original)]
    if candidate is not None:
        paths += [('reduced_to_reduced', candidate, candidate), ('full_to_reduced', original, candidate)]
    for i in range(repeats):
        for label, before, after in (paths if i % 2 == 0 else reversed(paths)):
            prime = checked_completion(server, before, row['expected'], False, 1234+i)
            measured = checked_completion(server, after, row['expected'], True, 1234+i)
            row['pairs'].append({'path': label, 'repeat': i, 'prompt_common_prefix': common_prefix(before, after),
                                 'prime': prime, 'measured': measured})
    row['summary'] = {}
    for label, _, _ in paths:
        pairs = [p for p in row['pairs'] if p['path'] == label]
        runs = [p['measured'] for p in pairs]
        row['summary'][label] = {
            'median_cached_tokens': statistics.median(r['reported_cache_n'] for r in runs),
            'median_processed_tokens': statistics.median(r['evaluated_prompt_n'] for r in runs),
            'median_prefill_ms': statistics.median(r['prompt_ms'] for r in runs),
            'median_completion_wall_ms': statistics.median(r['wall_ms'] for r in runs),
            'median_pair_wall_ms': statistics.median(p['prime']['wall_ms'] + p['measured']['wall_ms'] for p in pairs),
            'exact_matches': sum(r['exact_match'] for r in runs)}
    row['quality_pass'] = all(p[k]['exact_match'] for p in row['pairs'] for k in ('prime', 'measured'))
    row['warm_reuse_observed'] = all(p['measured']['reported_cache_n'] > 0 for p in row['pairs']
                                    if p['path'] != 'full_to_reduced')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--exe', type=Path, required=True)
    p.add_argument('--port', type=int, default=8087)
    p.add_argument('--timeout', type=int, default=300)
    p.add_argument('--repeats', type=int, default=3)
    p.add_argument('--add-special', action='store_true')
    p.add_argument('--output', type=Path, required=True)
    p.add_argument('--model-label', required=True)
    p.add_argument('--engine-revision', required=True)
    args = p.parse_args()
    base.require(1 <= args.port <= 65535 and 1 <= args.timeout <= 600 and 1 <= args.repeats <= 10, 'invalid limits')
    exe = args.exe.resolve(strict=True)
    base.require(not args.output.exists(), 'refusing to overwrite result')
    server = base.Server(args.port, args.timeout)
    base.require(server.call('/health').get('status') == 'ok', 'server not ready')
    report = {'schema': 'sco-phase8-cache-diagnostic-v1', 'utc': datetime.now(timezone.utc).isoformat(),
              'model_label_operator': args.model_label, 'engine_revision_operator': args.engine_revision,
              'fixture_exe_sha256': base.sha(exe), 'platform': platform.platform(), 'repeats': args.repeats,
              'add_special': args.add_special, 'cases': [], 'errors': []}
    for name in base.CASES:
        try:
            row, original, candidate = prepare(server, exe, name, args.add_special)
            report['cases'].append(row)
            run_case(server, row, original, candidate, args.repeats)
            print(name, row['summary'], flush=True)
        except (base.ContractError, OSError, http.client.HTTPException, ValueError, subprocess.SubprocessError, KeyError) as exc:
            report['errors'].append({'case': name, 'error': str(exc)})
            break
    models = {pair[k]['model'] for row in report['cases'] for pair in row['pairs'] for k in ('prime', 'measured')}
    report['server_models'] = sorted(models)
    if len(models) != 1:
        report['errors'].append({'error': 'expected one stable server model alias'})
    report['complete'] = not report['errors'] and len(report['cases']) == len(base.CASES)
    report['quality_gate_pass'] = report['complete'] and sum(r['approved'] for r in report['cases']) == 3 and all(r['quality_pass'] for r in report['cases'])
    report['warm_reuse_observed'] = report['complete'] and all(r['warm_reuse_observed'] for r in report['cases'])
    with args.output.open('x', encoding='utf-8') as f:
        json.dump(report, f, indent=2, allow_nan=False)
        f.write('\n')
    print('Report:', args.output, 'quality_gate_pass:', report['quality_gate_pass'], 'warm_reuse_observed:', report['warm_reuse_observed'])
    return 0 if report['quality_gate_pass'] and report['warm_reuse_observed'] else 1


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (base.ContractError, OSError, http.client.HTTPException, ValueError, subprocess.SubprocessError) as e:
        print('Cache diagnostic failed:', e, file=sys.stderr)
        sys.exit(1)
