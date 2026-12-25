"""Opt-in, loopback-only SCO Phase 8.0 controlled measurement runner."""
import argparse
from collections import Counter
from datetime import datetime, timezone
import hashlib
import http.client
import json
import math
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import time

CASES = ('repeat8', 'repeat32', 'replacement', 'historical')
MAX_RESPONSE = 8 * 1024 * 1024
MAX_TOKENS = 8192


class ContractError(RuntimeError):
    pass


def require(condition, message):
    if not condition:
        raise ContractError(message)


def integer(x):
    return type(x) is int and x >= 0


def duration(x):
    return type(x) in (int, float) and math.isfinite(x) and x >= 0


def sha(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


class Server:
    def __init__(self, port, timeout):
        self.port = port
        self.timeout = timeout

    def call(self, path, payload=None):
        conn = http.client.HTTPConnection('127.0.0.1', self.port, timeout=self.timeout)
        try:
            body = None if payload is None else json.dumps(payload).encode('utf-8')
            conn.request('GET' if payload is None else 'POST', path, body,
                         {'Content-Type': 'application/json', 'Connection': 'close'})
            res = conn.getresponse()
            data = res.read(MAX_RESPONSE + 1)
            require(len(data) <= MAX_RESPONSE, 'HTTP response exceeds budget')
            require(res.status == 200, f'{path}: HTTP {res.status}: {data[:300]!r}')
            obj = json.loads(data)
            # Only the read-only slots endpoint has a top-level array response.
            if path == '/slots' and payload is None:
                require(isinstance(obj, list), f'{path}: invalid response')
            else:
                require(isinstance(obj, dict) and 'error' not in obj, f'{path}: invalid response')
            return obj
        finally:
            conn.close()


def native(exe, *args):
    proc = subprocess.run([str(exe), *map(str, args)], capture_output=True, timeout=15, check=True)
    require(len(proc.stdout) <= MAX_RESPONSE, 'native response exceeds budget')
    obj = json.loads(proc.stdout)
    require(isinstance(obj, dict), 'invalid native response')
    return obj


def render(server, messages, add_special):
    started = time.perf_counter_ns()
    require(isinstance(messages, list) and messages, 'empty fixture')
    for m in messages:
        require(isinstance(m, dict) and set(m) == {'role', 'content'} and
                m['role'] == 'user' and isinstance(m['content'], str) and m['content'], 'invalid fixture message')
    prompt = server.call('/apply-template', {'messages': messages}).get('prompt')
    require(isinstance(prompt, str) and prompt, 'missing rendered prompt')
    # Narrow fixture contract: template must preserve all literal messages and
    # counts in order. Not a general chat-template semantic validator.
    for text, count in Counter(m['content'] for m in messages).items():
        require(prompt.count(text) == count, 'template lost or duplicated fixture text')
    offset = 0
    for m in messages:
        found = prompt.find(m['content'], offset)
        require(found >= 0, 'template changed fixture order')
        offset = found + len(m['content'])
    tokens = server.call('/tokenize', {'content': prompt, 'add_special': add_special,
                                       'parse_special': True, 'with_pieces': False}).get('tokens')
    require(isinstance(tokens, list) and 0 < len(tokens) <= MAX_TOKENS and
            all(integer(t) for t in tokens), 'invalid token sequence or budget exceeded')
    return tokens, (time.perf_counter_ns()-started)/1e6


def complete(server, tokens, expected, cache, seed):
    started = time.perf_counter_ns()
    reply = server.call('/completion', {'prompt': tokens, 'n_predict': 32, 'temperature': 0.0,
                                        'seed': seed, 'stream': False, 'cache_prompt': cache,
                                        'id_slot': 0})
    elapsed = (time.perf_counter_ns()-started)/1e6
    require(reply.get('truncated') is False, 'completion truncated or missing truncation status')
    require(type(reply.get('tokens_evaluated')) is int and reply['tokens_evaluated'] == len(tokens),
            'engine prompt count does not equal measured token array')
    require(isinstance(reply.get('model'), str) and bool(reply['model']), 'missing model identity')
    content = reply.get('content')
    timings = reply.get('timings')
    require(isinstance(content, str) and isinstance(timings, dict), 'missing completion content/timings')
    require(duration(timings.get('prompt_ms')) and duration(timings.get('predicted_ms')),
            'invalid completion timings')
    require(integer(timings.get('prompt_n')) and integer(timings.get('predicted_n')),
            'invalid engine timing counts')
    require(0 < timings['predicted_n'] <= 32, 'invalid generation token count')
    cached = timings.get('cache_n')
    require(cached is None or integer(cached), 'invalid cache count')
    require(cached is None or cached <= len(tokens), 'cache count exceeds prompt')
    return {'answer': content, 'exact_match': content.strip().casefold() == expected.casefold(),
            'prompt_tokens': len(tokens), 'prompt_ms': timings['prompt_ms'],
            'generated_tokens': timings['predicted_n'], 'generation_ms': timings['predicted_ms'],
            'evaluated_prompt_n': timings['prompt_n'], 'reported_cache_n': cached,
            'wall_ms': elapsed, 'cache_requested': cache, 'model': reply.get('model')}


def run_case(server, exe, name, repeats, add_special):
    fixture = native(exe, 'emit', name)
    require(fixture.get('case') == name and isinstance(fixture.get('expected'), str), 'invalid fixture identity')
    require(integer(fixture.get('omissions')) and duration(fixture.get('build_compile_us')), 'invalid fixture statistics')
    original, render_ms = render(server, fixture['original'], add_special)
    result = {'case': name, 'expected': fixture['expected'], 'omissions': fixture['omissions'],
              'build_compile_us': fixture['build_compile_us'], 'original_render_tokenize_ms': render_ms,
              'original_tokens': len(original), 'runs': []}
    try:
        candidate, candidate_ms = render(server, fixture['candidate'], add_special)
    except (ContractError, OSError, http.client.HTTPException, ValueError) as exc:
        # A candidate render failure must never send a reduced context.
        result['status'] = 'candidate_template_or_tokenizer_rejected'
        result['reason'] = str(exc)
        candidate = None
    if candidate is not None:
        result.update(candidate_tokens=len(candidate), candidate_render_tokenize_ms=candidate_ms)
        gate = native(exe, 'assess', name, len(original), len(candidate))
        approved = gate.get('approved')
        require(type(approved) is bool and duration(gate.get('verify_us')), 'invalid gate result')
        require(gate.get('messages') == fixture['candidate' if approved else 'original'], 'gate output mismatch')
        require(not approved or (name != 'historical' and len(candidate) < len(original)), 'unsafe gate approval')
        result['verify_us'] = gate['verify_us']
        result['status'] = 'approved' if approved else 'original_only'
        if approved:
            result['token_reduction_pct'] = 100*(len(original)-len(candidate))/len(original)
        else:
            candidate = None
    for i in range(repeats):
        variants = [('original', original)]
        if candidate is not None:
            variants.append(('candidate', candidate))
        if i % 2:
            variants.reverse()
        for label, tokens in variants:
            # Cache disabled is a request, not proof of a physically cold cache.
            run = complete(server, tokens, fixture['expected'], False, 1234+i)
            result['runs'].append(dict(run, variant=label, repeat=i))
    for label in ('original', 'candidate'):
        runs = [r for r in result['runs'] if r['variant'] == label]
        if runs:
            result[label+'_median_prefill_ms'] = statistics.median(r['prompt_ms'] for r in runs)
            result[label+'_median_wall_ms'] = statistics.median(r['wall_ms'] for r in runs)
            result[label+'_exact_matches'] = sum(r['exact_match'] for r in runs)
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--exe', type=Path, required=True)
    p.add_argument('--port', type=int, default=8080)
    p.add_argument('--timeout', type=int, default=180)
    p.add_argument('--repeats', type=int, default=3)
    p.add_argument('--add-special', action='store_true', help='explicitly ask tokenizer to add special tokens')
    p.add_argument('--output', type=Path, required=True)
    p.add_argument('--model-label', required=True, help='operator-recorded GGUF identity/quantization')
    p.add_argument('--engine-revision', required=True, help='operator-recorded server build revision')
    args = p.parse_args()
    require(1 <= args.port <= 65535 and 1 <= args.timeout <= 600 and 1 <= args.repeats <= 10, 'invalid limits')
    exe = args.exe.resolve(strict=True)
    require(not args.output.exists(), 'refusing to overwrite result')
    server = Server(args.port, args.timeout)
    require(server.call('/health').get('status') == 'ok', 'server not ready')
    report = {'schema': 'sco-phase8-controlled-v1', 'utc': datetime.now(timezone.utc).isoformat(),
              'model_label_operator': args.model_label, 'engine_revision_operator': args.engine_revision,
              'fixture_exe_sha256': sha(exe), 'platform': platform.platform(), 'repeats': args.repeats,
              'add_special': args.add_special, 'mode': 'native token-array completion, cache disabled requested',
              'cases': [], 'errors': []}
    for name in CASES:
        try:
            row = run_case(server, exe, name, args.repeats, args.add_special)
            report['cases'].append(row)
            print(name, row['status'], row['original_tokens'], row.get('candidate_tokens'), flush=True)
        except (ContractError, OSError, http.client.HTTPException, ValueError, subprocess.SubprocessError, KeyError) as exc:
            report['errors'].append({'case': name, 'error': str(exc)})
            print(name, 'ERROR', str(exc), file=sys.stderr, flush=True)
            # Stop after protocol or model failure; never label a partial run as qualified.
            break
    models = {r['model'] for row in report['cases'] for r in row['runs']}
    report['server_models'] = sorted(models)
    if len(models) != 1:
        report['errors'].append({'error': 'expected one stable server model alias'})
    report['complete'] = not report['errors'] and len(report['cases']) == len(CASES)
    report['approved_cases'] = sum(r['status'] == 'approved' for r in report['cases'])
    report['quality_gate_pass'] = (report['complete'] and report['approved_cases'] == 3 and
        all(r['original_exact_matches'] == args.repeats and
            (r['status'] != 'approved' or r['candidate_exact_matches'] == args.repeats) for r in report['cases']) and
        report['cases'][-1]['status'] == 'original_only')
    # Exclusive creation. Incomplete/corrupted files are never accepted as evidence.
    with args.output.open('x', encoding='utf-8') as f:
        json.dump(report, f, indent=2, allow_nan=False)
        f.write('\n')
    print('Report:', args.output, 'quality_gate_pass:', report['quality_gate_pass'])
    return 0 if report['quality_gate_pass'] else 1


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (ContractError, OSError, http.client.HTTPException, ValueError, subprocess.SubprocessError) as e:
        print('Benchmark failed:', e, file=sys.stderr)
        sys.exit(1)
