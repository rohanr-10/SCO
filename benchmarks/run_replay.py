"""Development-only, registered mixed-role teacher-forced replay (F/O, no reuse)."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import platform
import re
import sys
import time

from run_llama import Server, native, require, integer, duration, sha, MAX_RESPONSE

N_PREDICT = 128
MAX_PROMPT = 7168
# Independently registered checkpoint lengths and exact omission evidence.
# These are internally authored development cases, not independent labels.
CHECKPOINT_LENGTHS = {
    'repeat': (5, 7, 9), 'update': (5, 7, 9), 'scope': (5, 7, 9),
    'history': (5, 7, 9), 'dependency': (5, 7, 9), 'ordinary': (5, 7, 9),
    'incident': (8, 10, 12), 'build_report': (10, 12, 14, 16),
    'event_plan': (10, 12, 14), 'release_constraint': (10, 12, 14),
    'shipping_chain': (10, 12, 14), 'conflicting_reports': (10, 12, 14),
}
EPISODES = tuple(CHECKPOINT_LENGTHS)
# [omitted record/source, retained witness, reason (repeat=0, replacement=1)]
AUTHORIZED = {
    ('repeat', 1): [[2, 3, 0]], ('repeat', 2): [[2, 3, 0]],
    ('update', 1): [[2, 3, 1]], ('incident', 0): [[2, 4, 1]],
    ('build_report', 0): [[2, 6, 0]], ('build_report', 1): [[2, 6, 0]],
    ('build_report', 2): [[2, 6, 0]],
    ('event_plan', 0): [[2, 6, 0], [4, 8, 0]],
    ('event_plan', 1): [[2, 6, 0], [4, 8, 0]],
    ('shipping_chain', 0): [[4, 6, 1]],
}


def immutable_fixture(exe, name, index):
    row = native(exe, 'emit', name, index)
    require(row.get('episode') == name and row.get('checkpoint') == index, 'fixture identity mismatch')
    require(duration(row.get('compile_us')), 'invalid compile time')
    row.pop('compile_us')  # nondeterministic timing excluded from registration
    require(isinstance(row['expected'], str) and row['expected'], 'missing expected answer')
    full, reduced = row['original'], row['candidate']
    require(isinstance(full, list) and len(full) == CHECKPOINT_LENGTHS[name][index], 'wrong checkpoint length')
    for i, m in enumerate(full, 1):
        require(set(m) == {'id', 'role', 'kind', 'content'} and type(m['id']) is int and m['id'] == i
                and m['kind'] == 'plain_text' and m['role'] in ('system', 'user', 'assistant')
                and isinstance(m['content'], str) and m['content'], 'invalid fixture message')
    require(full[0]['role'] == 'system' and full[-1]['role'] == 'user', 'unexpected role order')
    authorized = AUTHORIZED.get((name, index), [])
    removed = [g[0] for g in authorized]
    require(reduced == [m for m in full if m['id'] not in removed], 'unauthorized source change')
    require(row['grants'] == authorized, 'grant evidence mismatch')
    retained = {m['id'] for m in reduced}
    require(all(m['id'] in retained for m in full if m['role'] != 'user') and
            all(m['id'] in retained for m in full[-4:]) and
            all(p in retained for p in row['pins']) and
            all(d[1] in retained for d in row['dependencies']) and
            all(g[1] in retained for g in row['grants']), 'protected source loss')
    return row


def corpus(exe):
    require(native(exe, 'list') == {'episodes': [{'name': n, 'checkpoints': len(CHECKPOINT_LENGTHS[n])} for n in EPISODES]}, 'registry mismatch')
    rows = []
    for name in EPISODES:
        previous = []
        for index in range(len(CHECKPOINT_LENGTHS[name])):
            row = immutable_fixture(exe, name, index)
            require(row['original'][:len(previous)] == previous, 'nonappend-only transcript')
            previous = row['original']
            rows.append(row)
    return rows


def canonical(obj):
    return json.dumps(obj, sort_keys=True, ensure_ascii=True, separators=(',', ':'), allow_nan=False).encode('utf-8')


def digest(obj):
    return hashlib.sha256(canonical(obj)).hexdigest()


def render(server, messages):
    started = time.perf_counter_ns()
    wire = [{'role': m['role'], 'content': m['content']} for m in messages]
    prompt = server.call('/apply-template', {'messages': wire}).get('prompt')
    require(isinstance(prompt, str) and prompt and len(prompt) <= MAX_RESPONSE, 'missing/oversized prompt')
    # Longest-first nonoverlapping literal scan, so short assistant replies
    # inside a longer user message are not mistaken for duplicate messages.
    # This detects dropped/duplicated/reordered fixture text, not general
    # role-marker correctness or chat-route parity.
    texts = [m['content'] for m in wire]
    pattern = '|'.join(re.escape(t) for t in sorted(set(texts), key=lambda t: (-len(t), t)))
    seen = re.findall(r'(?<!\w)(?:' + pattern + r')(?!\w)', prompt)
    require(seen == texts, 'template changed literal message sequence')
    tokens = server.call('/tokenize', {'content': prompt, 'add_special': False,
                                       'parse_special': True, 'with_pieces': False}).get('tokens')
    require(isinstance(tokens, list) and 0 < len(tokens) <= MAX_PROMPT and
            all(integer(t) and t <= 2147483647 for t in tokens), 'invalid token sequence or budget exceeded')
    return tokens, (time.perf_counter_ns()-started)/1e6


def complete(server, tokens, expected, seed, model_path=None):
    start = time.perf_counter_ns()
    reply = server.call('/completion', {'prompt': tokens, 'n_predict': N_PREDICT, 'temperature': 0.0,
                                        'seed': seed, 'stream': False, 'cache_prompt': False, 'id_slot': 0})
    wall = (time.perf_counter_ns()-start)/1e6
    require(reply.get('truncated') is False and type(reply.get('tokens_evaluated')) is int and
            reply['tokens_evaluated'] == len(tokens), 'truncation or prompt count mismatch')
    t = reply.get('timings')
    require(isinstance(t, dict) and integer(t.get('prompt_n')) and t['prompt_n'] == len(tokens) and
            integer(t.get('cache_n')) and t['cache_n'] == 0, 'cold accounting violation')
    require(integer(t.get('predicted_n')) and 0 < t['predicted_n'] < N_PREDICT and
            duration(t.get('prompt_ms')) and duration(t.get('predicted_ms')), 'invalid timings or generation budget exhausted')
    model, content = reply.get('model'), reply.get('content')
    require(isinstance(model, str) and model and isinstance(content, str), 'missing model or answer')
    require(model_path is None or Path(model).resolve() == model_path, 'server model path mismatch')
    return {'answer': content, 'exact_match': content.strip().casefold() == expected.casefold(),
            'tokens': len(tokens), 'prefill_ms': t['prompt_ms'], 'generation_ms': t['predicted_ms'],
            'generated_tokens': t['predicted_n'], 'cached_tokens': t['cache_n'],
            'processed_tokens': t['prompt_n'], 'completion_wall_ms': wall, 'model': model}


def request(server, exe, fixture, arm, seed, model_path=None):
    start = time.perf_counter_ns()
    name, index = fixture['episode'], fixture['checkpoint']
    require(arm in ('F', 'O'), 'unknown treatment')
    if arm == 'O':
        # Regenerate through the actual C++ API per request, charging native
        # subprocess and verification overhead to O. No cached manifests used
        # as a substitute for actual compiler execution.
        native_start = time.perf_counter_ns()
        fresh = immutable_fixture(exe, name, index)
        require(fresh == fixture, 'fixture changed after registration')
        compile_wall = (time.perf_counter_ns()-native_start)/1e6
    else:
        compile_wall = 0.0
    original, original_ms = render(server, fixture['original'])
    forwarded = original
    approved = False
    reason = 'baseline' if arm == 'F' else 'no_grants'
    candidate_ms = gate_ms = 0.0
    if arm == 'O' and fixture['grants']:
        candidate_start = time.perf_counter_ns()
        try:
            candidate, _ = render(server, fixture['candidate'])
        except (RuntimeError, OSError, ValueError) as exc:
            # Original is already validated. Record the failure explicitly.
            candidate_ms = (time.perf_counter_ns()-candidate_start)/1e6
            reason = 'candidate_render_rejected: ' + str(exc)
        else:
            candidate_ms = (time.perf_counter_ns()-candidate_start)/1e6
            gate_start = time.perf_counter_ns()
            gate = native(exe, 'assess', name, index, len(original), len(candidate))
            gate_ms = (time.perf_counter_ns()-gate_start)/1e6
            approved = gate.get('approved')
            require(type(approved) is bool and gate.get('messages') == fixture['candidate' if approved else 'original'], 'native gate mismatch')
            require(approved == (len(candidate) < len(original)), 'unexpected gate decision')
            if approved:
                forwarded = candidate
            reason = 'approved' if approved else 'no_token_savings'
    row = complete(server, forwarded, fixture['expected'], seed, model_path)
    row.update(episode=name, checkpoint=index, arm=arm, approved=approved, reason=reason,
               original_tokens=len(original), original_render_ms=original_ms, candidate_render_ms=candidate_ms,
               native_prepare_ms=compile_wall, native_gate_ms=gate_ms,
               total_request_ms=(time.perf_counter_ns()-start)/1e6)
    return row


def register(args, exe, model, engine):
    rows = corpus(exe)
    return {'schema': 'sco-replay-development-manifest-v1', 'scope': 'twelve internally authored development episodes; not held-out',
            'source_tree_operator': args.source_tree, 'engine_revision_operator': args.engine_revision,
            'fixture_sha256': sha(exe), 'runner_sha256': sha(Path(__file__)),
            'transport_sha256': sha(Path(__file__).with_name('run_llama.py')),
            'model_sha256': sha(model), 'engine_binary_sha256': sha(engine), 'corpus_sha256': digest(rows),
            'settings': {'arms': ['F', 'O'], 'repeats': args.repeats, 'temperature': 0.0, 'seed_base': 8401,
                         'cache_prompt': False, 'max_prompt': MAX_PROMPT, 'n_predict': N_PREDICT,
                         'add_special': False, 'server_config_operator': args.server_config, 'port': args.port, 'timeout': args.timeout,
                         'scoring': 'strip + casefold exact match'},
            'fixtures': rows}


def campaign(server, exe, manifest, model=None):
    rows = []
    errors = []
    repeats = manifest['settings']['repeats']
    fixtures = manifest['fixtures']
    # Balanced arm order, independently replay each immutable episode.
    planned = len(fixtures)*repeats*2
    for i in range(repeats):
        for j, name in enumerate(EPISODES):
            arms = ['F', 'O'] if (i+j)%2 == 0 else ['O', 'F']
            for arm in arms:
                for fixture in (f for f in fixtures if f['episode'] == name):
                    try:
                        row = request(server, exe, fixture, arm, 8401+i, model)
                        rows.append(dict(row, repeat=i))
                    except Exception as exc:  # record partial campaign; never call it complete
                        errors.append({'episode': name, 'checkpoint': fixture['checkpoint'], 'arm': arm,
                                       'repeat': i, 'type': type(exc).__name__, 'message': str(exc)})
                        return summarize(rows, errors, planned)
        # Balanced order is fixed above; no result-dependent reordering.
    return summarize(rows, errors, planned)


def summarize(rows, errors, planned):
    complete_run = not errors and len(rows) == planned
    summary = {'planned_requests': planned, 'completed_requests': len(rows), 'complete': complete_run,
               'quality_gate_pass': complete_run and all(r['exact_match'] for r in rows),
               'rows': rows, 'errors': errors}
    if complete_run:
        full = {(r['episode'],r['checkpoint'],r['repeat']):r for r in rows if r['arm']=='F'}
        opt = {(r['episode'],r['checkpoint'],r['repeat']):r for r in rows if r['arm']=='O'}
        require(full.keys() == opt.keys() and len(full)*2 == planned, 'pair identity mismatch')
        summary['paired'] = {'both_correct': sum(full[k]['exact_match'] and opt[k]['exact_match'] for k in full),
                             'new_errors': sum(full[k]['exact_match'] and not opt[k]['exact_match'] for k in full),
                             'corrected_errors': sum(not full[k]['exact_match'] and opt[k]['exact_match'] for k in full),
                             'both_wrong': sum(not full[k]['exact_match'] and not opt[k]['exact_match'] for k in full),
                             'approved': sum(r['approved'] for r in opt.values()),
                             'candidate_render_rejections': sum(r['reason'].startswith('candidate_render_rejected') for r in opt.values()),
                             'pooled_token_reduction_pct': 100*(1-sum(r['tokens'] for r in opt.values())/sum(r['tokens'] for r in full.values()))}
        summary['episode_trajectories'] = [{'episode': name, 'repeat': i,
            'F_total_ms': sum(r['total_request_ms'] for r in full.values() if r['episode']==name and r['repeat']==i),
            'O_total_ms': sum(r['total_request_ms'] for r in opt.values() if r['episode']==name and r['repeat']==i)}
            for name in EPISODES for i in sorted({r['repeat'] for r in rows})]
    return summary


def write_new(path, obj):
    with path.open('x', encoding='utf-8') as f:
        json.dump(obj, f, ensure_ascii=True, indent=2, allow_nan=False)
        f.write('\n')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--exe', type=Path, required=True)
    p.add_argument('--model-file', type=Path, required=True)
    p.add_argument('--engine-bin', type=Path, required=True)
    p.add_argument('--source-tree', required=True)
    p.add_argument('--engine-revision', required=True)
    p.add_argument('--server-config', required=True)
    p.add_argument('--manifest', type=Path, required=True)
    p.add_argument('--register-only', action='store_true')
    p.add_argument('--output', type=Path)
    p.add_argument('--port', type=int, default=8087)
    p.add_argument('--timeout', type=int, default=300)
    p.add_argument('--repeats', type=int, default=1)
    args = p.parse_args()
    require(1 <= args.port <= 65535 and 1 <= args.timeout <= 600 and 1 <= args.repeats <= 3, 'invalid limits')
    require(re.fullmatch('[0-9a-f]{40}', args.source_tree) is not None and
            args.engine_revision == '571d0d540df04f25298d0e159e520d9fc62ed121', 'unexpected source identity')
    require(bool(args.server_config) and len(args.server_config)<=512, 'missing server configuration')
    exe, model, engine = (path.resolve(strict=True) for path in (args.exe, args.model_file, args.engine_bin))
    manifest = register(args, exe, model, engine)
    if args.register_only:
        require(args.output is None, 'registration does not run inference')
        write_new(args.manifest, manifest)
        print('Registered development corpus:', manifest['corpus_sha256'], 'manifest:', digest(manifest))
        return 0
    require(args.output is not None and not args.output.exists(), 'new output path required')
    with args.manifest.open('rb') as f:
        raw = f.read(MAX_RESPONSE+1)
    require(len(raw)<=MAX_RESPONSE and canonical(json.loads(raw))==canonical(manifest), 'registered manifest mismatch')
    server = Server(args.port,args.timeout)
    require(server.call('/health').get('status')=='ok','server not ready')
    report = campaign(server,exe,manifest,model)
    report.update(schema='sco-replay-development-results-v1', manifest_sha256=digest(manifest),
                  utc=datetime.now(timezone.utc).isoformat(), platform=platform.platform(),
                  scope='teacher-forced, cold F/O only; development diagnostic; not qualification')
    write_new(args.output,report)
    print('Report:', args.output, 'completed:', report['completed_requests'], '/', report['planned_requests'],
          'strict exact gate:', report['quality_gate_pass'], 'paired:', report.get('paired'))
    return 0 if report['quality_gate_pass'] else 1


if __name__ == '__main__':
    sys.exit(main())
