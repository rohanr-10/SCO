"""D6b-b diagnostic: frozen development paths, measured sequential cache work.
Not an online optimizer or a production dispatch adapter.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import time

import run_projection_trajectory as tr
import run_projection_restoration as audit
import run_projection_adapter as adapter
import run_replay as replay
import run_sequential as seq
from run_trajectory import read
from run_llama import Server, require, sha, integer, duration

EXPECTED = (*tr.ANSWERS, 'SQLite')
N_PREDICT = replay.N_PREDICT


def registration(report, old, engine, model):
    c = report['configuration']
    require(c['source_tree_operator'] == audit.BASE_TREE and
            c['engine_revision_operator'] == adapter.ENGINE and
            c['model_sha256'] == adapter.MODEL_SHA and
            c['registry'] == 'd6a-six-authored-four-step-v1' and
            c['generated_suffix_bound'] == tr.G and
            c['tokenization'] == dict(add_special=False, parse_special=True, with_pieces=False),
            'historical registration mismatch')
    require(c['exe_sha256'] == sha(old) and c['engine_sha256'] == sha(engine) and
            c['model_sha256'] == sha(model) and set(c['runner_files']) == set(audit.RUNNERS) and
            all(c['runner_files'][n] == sha(Path(__file__).with_name(n)) for n in audit.RUNNERS),
            'historical file identity mismatch')
    return c


def recapture(server, report, old):
    audit.validate(report, old)
    require(audit.same(tr.capture(server, old, report['configuration']), report),
            'live rendering/token recapture differs from historical artifact')


def schedule(report, restored):
    """One cold prime per arm, then warm. Same seed for paired checkpoints.
    Dedup/gated identical paths are collapsed, never counted as independent runs.
    """
    jobs = []
    for j, case in enumerate(tr.CASES):
        rows = [r for r in report['rows'] if r['case'] == case]
        require(len(rows) == tr.STEPS and [r['checkpoint'] for r in rows] == list(range(tr.STEPS)),
                'case checkpoint registration')
        for r in rows:
            require(r['renders']['simple_dedup'] == r['renders'][r['selected']],
                    'dedup and gated no longer identical; separate arms required')
        arms = [('full', None), ('gated', None)]
        if j % 2: arms.reverse()
        arms.extend(('restore', s['restore_at']) for s in restored['scenarios'] if s['case'] == case)
        for arm, at in arms:
            prompts = [audit.tokens(r, 'full' if arm == 'full' or (at is not None and i >= at)
                                    else 'gated') for i, r in enumerate(rows)]
            jobs.append(dict(case=case, arm=arm, restore_at=at, prompts=prompts,
                             seeds=[8401+tr.STEPS*j+i for i in range(tr.STEPS)]))
    require(len(jobs) == 18 and sum(len(j['prompts']) for j in jobs) == 72,
            'unexpected registered diagnostic size')
    return jobs


def completion(server, tokens, seed, warm, model):
    start = time.perf_counter_ns()
    r = server.call('/completion', dict(prompt=tokens, n_predict=N_PREDICT, temperature=0.0,
                    seed=seed, stream=False, cache_prompt=warm, id_slot=0))
    wall = (time.perf_counter_ns()-start)/1e6
    t = r.get('timings')
    require(r.get('truncated') is False and type(r.get('tokens_evaluated')) is int and
            r['tokens_evaluated'] == len(tokens), 'prompt count or truncation')
    require(isinstance(t, dict) and all(integer(t.get(k)) for k in ('prompt_n','cache_n','predicted_n')) and
            t['prompt_n'] > 0 and t['prompt_n']+t['cache_n'] == len(tokens) and
            (warm or t['cache_n'] == 0), 'cache accounting violation')
    require(0 < t['predicted_n'] <= N_PREDICT and duration(t.get('prompt_ms')) and
            duration(t.get('predicted_ms')) and r.get('stop_type') in ('eos','word','limit'),
            'invalid generation termination or timing')
    answer, alias = r.get('content'), r.get('model')
    require(type(answer) is str and len(answer) <= 16384 and type(alias) is str and alias and
            (model is None or Path(alias).resolve() == model), 'answer or model mismatch')
    return dict(answer=answer, model=alias, prompt_tokens=len(tokens), processed_tokens=t['prompt_n'],
                cached_tokens=t['cache_n'], generated_tokens=t['predicted_n'], stop_type=r['stop_type'],
                prefill_ms=t['prompt_ms'], generation_ms=t['predicted_ms'], completion_wall_ms=wall)


def totals(rows):
    keys = ('prompt_tokens','processed_tokens','cached_tokens','generated_tokens','prefill_ms',
            'generation_ms','completion_wall_ms')
    return dict(requests=len(rows), strict_correct=sum(r['correct'] for r in rows),
                cache_bound_violations=sum(not r['within_conditional_bounds'] for r in rows),
                **{k:sum(r[k] for r in rows) for k in keys})


def summarize(rows, attempts, errors):
    complete = attempts == len(rows) == 72 and not errors
    summary = dict(planned_requests=72, attempted_requests=attempts, completed_requests=len(rows),
                   complete=complete, actual_cache_authority=False, live_cache_aware_qualified=False)
    if not complete: return summary
    full = {(r['case'],r['checkpoint']):r for r in rows if r['arm']=='full'}
    gated = {(r['case'],r['checkpoint']):r for r in rows if r['arm']=='gated'}
    require(len(full)==len(gated)==24 and set(full)==set(gated),'paired row mismatch')
    summary.update(full=totals(list(full.values())), gated=totals(list(gated.values())),
                   new_strict_errors=sum(full[k]['correct'] and not gated[k]['correct'] for k in full),
                   cache_bound_violations=sum(not r['within_conditional_bounds'] for r in rows),
                   restoration=[])
    for key in sorted({(r['case'],r['restore_at']) for r in rows if r['arm']=='restore'}):
        group = [r for r in rows if r['arm']=='restore' and (r['case'],r['restore_at'])==key]
        require(len(group)==4 and {r['checkpoint'] for r in group}==set(range(4)),'restore row mismatch')
        f = [full[(key[0],i)] for i in range(4)]
        g = [gated[(key[0],i)] for i in range(4)]
        t = totals(group)
        summary['restoration'].append(dict(case=key[0], restore_at=key[1], **t,
            processed_delta_vs_full=t['processed_tokens']-totals(f)['processed_tokens'],
            processed_delta_vs_gated=t['processed_tokens']-totals(g)['processed_tokens'],
            new_strict_errors=sum(full[(key[0],r['checkpoint'])]['correct'] and not r['correct'] for r in group)))
    return summary


def campaign(server, jobs, model, progress=False):
    rows, errors, attempts = [], [], 0
    for job in jobs:
        prior, generated = None, 0
        for i, tokens in enumerate(job['prompts']):
            where = dict(case=job['case'], arm=job['arm'], restore_at=job['restore_at'], checkpoint=i)
            attempts += 1
            try:
                r = completion(server,tokens,job['seeds'][i],i>0,model)
                bounds = seq.reuse_bounds(tokens,prior,generated)
                r.update(where, expected=EXPECTED[i], seed=job['seeds'][i], cache_requested=i>0,
                         token_digest=replay.digest(tokens), conditional_cache_bounds=bounds,
                         within_conditional_bounds=bounds[0]<=r['cached_tokens']<=bounds[1],
                         correct=r['answer'].strip().casefold()==EXPECTED[i].casefold() and r['stop_type']!='limit')
                rows.append(r)
                prior, generated = tokens, r['generated_tokens']
            except Exception as exc:
                errors.append(dict(where, error_type=type(exc).__name__, message=str(exc)[:2048]))
                return dict(rows=rows, errors=errors, summary=summarize(rows,attempts,errors))
        if progress: print('Completed:',job['case'],job['arm'],job['restore_at'],len(rows),'/72',flush=True)
    return dict(rows=rows,errors=errors,summary=summarize(rows,attempts,errors))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('historical','historical-exe','restoration-exe','model-file','engine-bin','output'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--source-tree',required=True); p.add_argument('--engine-revision',required=True)
    p.add_argument('--port',type=int,default=8087); p.add_argument('--timeout',type=int,default=300)
    p.add_argument('--exclusive-server',action='store_true',help='operator attests sole use of pinned local server')
    a=p.parse_args()
    require(a.exclusive_server and len(a.source_tree)==40 and all(c in '0123456789abcdef' for c in a.source_tree) and
            a.engine_revision==adapter.ENGINE and 1<=a.port<=65535 and 1<=a.timeout<=300 and
            not a.output.exists(),'invalid configuration or missing exclusive-server attestation')
    report=read(a.historical)
    old,new,model,engine=(x.resolve(strict=True) for x in (a.historical_exe,a.restoration_exe,a.model_file,a.engine_bin))
    c=registration(report,old,engine,model)
    new_hash=sha(new); runner_hash=sha(Path(__file__)); audit_hash=sha(Path(audit.__file__))
    server=Server(a.port,a.timeout)
    observed=seq.preflight(server,model)
    require(observed==c['observed_server'],'historical server configuration drift')
    recapture(server,report,old)
    restored=audit.analyze(report,new)
    jobs=schedule(report,restored)
    require(seq.preflight(server,model)==observed,'server preflight drift')
    result=campaign(server,jobs,model,True)
    try:
        require(seq.preflight(server,model)==observed and registration(report,old,engine,model)==c and
                sha(new)==new_hash and sha(Path(__file__))==runner_hash and sha(Path(audit.__file__))==audit_hash,
                'postflight identity drift')
    except Exception as exc:
        result['errors'].append(dict(error_type=type(exc).__name__,message=str(exc)[:2048],phase='postflight'))
        result['summary']=summarize(result['rows'],result['summary']['attempted_requests'],result['errors'])
    result.update(schema='sco-projection-measured-development-v1',historical_digest=replay.digest(report),
                  source_tree_operator=a.source_tree,engine_revision_operator=a.engine_revision,
                  restoration_exe_sha256=new_hash,runner_sha256=runner_hash,audit_sha256=audit_hash,
                  observed_server=observed,settings=dict(n_predict=N_PREDICT,temperature=0,teacher_forced=True,
                  operator_attested_exclusive_server=True,precomputed_paths=True,restore_in_place=True,
                  dedup_equals_gated=True,cache_authority=False))
    replay.write_new(a.output,result)
    print(json.dumps(result['summary'],indent=2)); print('Results:',a.output)
    return 0 if result['summary']['complete'] else 1


if __name__=='__main__':
    try: sys.exit(main())
    except (RuntimeError,OSError,ValueError,KeyError,TypeError,subprocess.SubprocessError) as exc:
        print(f'Diagnostic rejected: {exc}',file=sys.stderr); sys.exit(1)
