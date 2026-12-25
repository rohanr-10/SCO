"""Sequential warm F/O diagnostic; conditional C shadow, never live cache authorization."""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import platform
import re
import statistics
import subprocess
import sys
import time

import run_replay as replay
import run_comparative as comp
from run_llama import Server, require, sha, integer, duration, native, MAX_RESPONSE
from run_cache import common_prefix


def reuse_bounds(prompt, prior, generated):
    """Conditional on full prior prompt still resident, followed by <=generated tokens.

    No assertion about actual slot identity, retention, or generated token contents.
    """
    if prior is None:
        return [0, 0]
    lower = min(common_prefix(prompt, prior), len(prompt)-1)
    upper = lower
    if lower == len(prior):
        upper = min(len(prompt)-1, lower+generated)
    return [lower, upper]


def native_shadow(exe, original, candidate, prior):
    sequences = (original, candidate, prior or [])
    require(all(len(s)<=replay.MAX_PROMPT and all(integer(t) and t<=2147483647 for t in s) for s in sequences), 'shadow token limit')
    payload = ' '.join([str(int(prior is not None))]+[part for s in sequences for part in (str(len(s)), ' '.join(map(str,s)))])
    p = subprocess.run([str(exe)], input=payload.encode('ascii'), capture_output=True, timeout=15, check=True)
    require(len(p.stdout)<=4096, 'shadow output limit')
    r = json.loads(p.stdout)
    o = reuse_bounds(original,prior,0)[0]
    c = reuse_bounds(candidate,prior,0)[0]
    expected = dict(original_reused=o,candidate_reused=c,original_new=len(original)-o,candidate_new=len(candidate)-c,
                    permits_candidate=len(candidate)<len(original) and len(candidate)-c<len(original)-o)
    require(isinstance(r,dict) and replay.canonical(r)==replay.canonical(expected), 'native shadow mismatch')
    return r


def shadow(exe, original, candidate, prior, generated):
    r = native_shadow(exe,original,candidate,prior)
    ob, cb = reuse_bounds(original,prior,generated), reuse_bounds(candidate,prior,generated)
    on = [len(original)-ob[1],len(original)-ob[0]]
    cn = [len(candidate)-cb[1],len(candidate)-cb[0]]
    if len(candidate)>=len(original):
        verdict = 'no_token_reduction'
    elif cn[1]<on[0]:
        verdict = 'candidate_fewer_new_tokens_under_assumptions'
    elif cn[0]>=on[1]:
        verdict = 'original_no_more_new_tokens_under_assumptions'
    else:
        verdict = 'ambiguous_suffix'
    return dict(prior_prompt_only_native=r,original_new_bounds=on,candidate_new_bounds=cn,
                conditional_verdict=verdict,actual_cache_authority=False)


def complete(server,tokens,expected,seed,model,cache):
    start = time.perf_counter_ns()
    reply = server.call('/completion',dict(prompt=tokens,n_predict=replay.N_PREDICT,temperature=0.0,seed=seed,
                                          stream=False,cache_prompt=cache,id_slot=0))
    wall = (time.perf_counter_ns()-start)/1e6
    require(reply.get('truncated') is False and type(reply.get('tokens_evaluated')) is int and
            reply['tokens_evaluated']==len(tokens),'prompt count or truncation')
    t = reply.get('timings')
    require(isinstance(t,dict) and all(integer(t.get(k)) for k in ('prompt_n','cache_n','predicted_n')) and
            t['prompt_n']>0 and t['prompt_n']+t['cache_n']==len(tokens) and
            (cache or t['cache_n']==0),'cache accounting violation')
    require(0<t['predicted_n']<replay.N_PREDICT and duration(t.get('prompt_ms')) and duration(t.get('predicted_ms')) and
            reply.get('stop_type') in ('eos','word'),'generation termination or timing violation')
    answer, alias = reply.get('content'),reply.get('model')
    require(isinstance(answer,str) and isinstance(alias,str) and alias and (model is None or Path(alias).resolve()==model),'model or answer mismatch')
    return dict(answer=answer,model=alias,exact_match=answer.strip().casefold()==expected.casefold(),
                format_diagnostic_match=comp.format_match(answer,expected),tokens=len(tokens),cached_tokens=t['cache_n'],
                processed_tokens=t['prompt_n'],generated_tokens=t['predicted_n'],prefill_ms=t['prompt_ms'],generation_ms=t['predicted_ms'],
                stop_type=reply['stop_type'],completion_wall_ms=wall)


def request(server,exe,shadow_exe,fixture,arm,seed,prior,generated,model=None):
    start = time.perf_counter_ns()
    name,index = fixture['episode'],fixture['checkpoint']
    require(arm in ('F','O'),'unknown arm')
    prepare_ms = gate_ms = candidate_ms = 0.0
    if arm=='O':
        t=time.perf_counter_ns()
        require(replay.immutable_fixture(exe,name,index)==fixture,'fixture drift')
        prepare_ms=(time.perf_counter_ns()-t)/1e6
    original,original_ms=replay.render(server,fixture['original'])
    forwarded=original
    candidate=None
    approved=False
    reason='baseline' if arm=='F' else 'no_grants'
    if arm=='O' and fixture['grants']:
        t=time.perf_counter_ns()
        try:
            candidate,_=replay.render(server,fixture['candidate'])
        except (RuntimeError,OSError,ValueError) as exc:
            reason='candidate_render_rejected: '+str(exc)
        candidate_ms=(time.perf_counter_ns()-t)/1e6
        if candidate is not None:
            t=time.perf_counter_ns()
            # O is explicitly a diagnostic cache-unaware arm. The native gate
            # validates the authorized partition and token savings, not warm KV validity.
            gate=native(exe,'assess',name,index,len(original),len(candidate))
            approved=gate.get('approved')
            require(type(approved) is bool and approved==(len(candidate)<len(original)) and
                    gate.get('messages')==fixture['candidate' if approved else 'original'],'native gate mismatch')
            gate_ms=(time.perf_counter_ns()-t)/1e6
            if approved:
                forwarded=candidate
            reason='approved' if approved else 'no_token_savings'
    row=complete(server,forwarded,fixture['expected'],seed,model,prior is not None)
    row.update(episode=name,checkpoint=index,arm=arm,approved=approved,reason=reason,original_tokens=len(original),
               original_render_ms=original_ms,candidate_render_ms=candidate_ms,native_prepare_ms=prepare_ms,native_gate_ms=gate_ms,
               total_request_ms=(time.perf_counter_ns()-start)/1e6,cache_requested=prior is not None)
    # All conditional analysis is separate from measured F/O request latency.
    t=time.perf_counter_ns()
    bounds=reuse_bounds(forwarded,prior,generated)
    row.update(conditional_cached_bounds=bounds,conditional_cache_consistent=bounds[0]<=row['cached_tokens']<=bounds[1],
               removed_sources=[g[0] for g in fixture['grants']] if approved else [],
               shadow=shadow(shadow_exe,original,candidate,prior,generated) if approved else None)
    row['shadow_analysis_ms']=(time.perf_counter_ns()-t)/1e6
    return row,forwarded


def summarize(rows,errors,manifest):
    fixtures,repeats=manifest['fixtures'],manifest['settings']['repeats']
    planned=len(fixtures)*repeats*2
    complete=not errors and len(rows)==planned
    out=dict(planned_requests=planned,completed_requests=len(rows),complete=complete,rows=rows,errors=errors,
             quality_gate_pass=complete and all(r['exact_match'] for r in rows),
             cache_observation_gate_pass=False,live_cache_aware_qualified=False)
    if not complete:
        return out
    keys={(f['episode'],f['checkpoint'],i) for f in fixtures for i in range(repeats)}
    by={a:{(r['episode'],r['checkpoint'],r['repeat']):r for r in rows if r['arm']==a} for a in ('F','O')}
    require(all(set(v)==keys for v in by.values()) and len(keys)*2==planned,'pair mismatch')
    full=by['F']
    out['arms']={}
    out['episode_trajectories']=[]
    for a,arm in by.items():
        values=list(arm.values())
        lat=[r['total_request_ms'] for r in values]
        changes=[]
        for name,i in sorted({(k[0],k[2]) for k in keys}):
            f=sum(r['total_request_ms'] for k,r in full.items() if k[0]==name and k[2]==i)
            v=sum(r['total_request_ms'] for k,r in arm.items() if k[0]==name and k[2]==i)
            require(f>0,'zero baseline latency')
            changes.append(100*(1-v/f))
            out['episode_trajectories'].append(dict(episode=name,repeat=i,arm=a,F_total_ms=f,arm_total_ms=v))
        out['arms'][a]=dict(requests=len(values),strict_correct=sum(r['exact_match'] for r in values),
            format_diagnostic_correct=sum(r['format_diagnostic_match'] for r in values),
            new_strict_errors=sum(full[k]['exact_match'] and not arm[k]['exact_match'] for k in keys),
            new_format_diagnostic_errors=sum(full[k]['format_diagnostic_match'] and not arm[k]['format_diagnostic_match'] for k in keys),
            prompt_tokens=sum(r['tokens'] for r in values),cached_tokens=sum(r['cached_tokens'] for r in values),
            processed_tokens=sum(r['processed_tokens'] for r in values),warm_requests=sum(r['cache_requested'] for r in values),
            warm_reuse_requests=sum(r['cache_requested'] and r['cached_tokens']>0 for r in values),approved=sum(r['approved'] for r in values),
            conditional_inconsistent=sum(not r['conditional_cache_consistent'] for r in values),
            total_request_ms=sum(lat),request_median_ms=statistics.median(lat),request_p95_ms=comp.p95(lat),
            median_paired_trajectory_reduction_pct=statistics.median(changes))
    for a,arm in by.items():
        base_values=list(full.values())
        values=list(arm.values())
        metrics=out['arms'][a]
        metrics['pooled_token_reduction_pct']=100*(1-metrics['prompt_tokens']/sum(r['tokens'] for r in base_values))
        metrics['processed_token_reduction_pct']=100*(1-metrics['processed_tokens']/sum(r['processed_tokens'] for r in base_values))
        metrics['aggregate_latency_reduction_pct']=100*(1-metrics['total_request_ms']/sum(r['total_request_ms'] for r in base_values))
        metrics['by_cache_request']={}
        for label,warm in (('prime',False),('warm',True)):
            selected=[r for r in values if r['cache_requested']==warm]
            lat=[r['total_request_ms'] for r in selected]
            metrics['by_cache_request'][label]=dict(requests=len(selected),prompt_tokens=sum(r['tokens'] for r in selected),
                processed_tokens=sum(r['processed_tokens'] for r in selected),cached_tokens=sum(r['cached_tokens'] for r in selected),
                total_request_ms=sum(lat),request_median_ms=statistics.median(lat),request_p95_ms=comp.p95(lat))
    shadows=[r['shadow'] for r in rows if r['shadow'] is not None]
    out['shadow_counts']={k:sum(s['conditional_verdict']==k for s in shadows) for k in sorted({s['conditional_verdict'] for s in shadows})}
    out['cache_observation_gate_pass']=all(r['conditional_cache_consistent'] for r in rows) and all(v['warm_reuse_requests']>0 for v in out['arms'].values())
    return out


def campaign(server,exe,shadow_exe,manifest,model=None,progress=False):
    rows,errors=[],[]
    for i in range(manifest['settings']['repeats']):
        for j,name in enumerate(replay.EPISODES):
            for arm in (('F','O') if (i+j)%2==0 else ('O','F')):
                prior,generated=None,0
                for fixture in (f for f in manifest['fixtures'] if f['episode']==name):
                    try:
                        row,prior=request(server,exe,shadow_exe,fixture,arm,8401+i,prior,generated,model)
                        generated=row['generated_tokens']
                        rows.append(dict(row,repeat=i))
                    except Exception as exc:
                        errors.append(dict(episode=name,checkpoint=fixture['checkpoint'],arm=arm,repeat=i,type=type(exc).__name__,message=str(exc)))
                        return summarize(rows,errors,manifest)
                if progress:
                    print('Completed trajectory:',name,arm,'repeat',i,'requests',len(rows),flush=True)
    return summarize(rows,errors,manifest)


def register(args,exe,shadow_exe,model,engine):
    m=replay.register(args,exe,model,engine)
    require(m['corpus_sha256']=='2779641aef2ac163dde1be8dfd0dd4784e4f95cec3d1a1ba8e656f455b803e9b','corpus identity mismatch')
    m.update(schema='sco-sequential-development-manifest-v1',runner_sha256=sha(Path(__file__)),
             replay_sha256=sha(Path(replay.__file__)),comparative_sha256=sha(Path(comp.__file__)),
             cache_diagnostic_sha256=sha(Path(__file__).with_name('run_cache.py')),shadow_binary_sha256=sha(shadow_exe),
             scope='F/O measured; conditional cache-work shadow only; not live C or qualification')
    m['settings'].update(cache_prompt='false first checkpoint of each trajectory; true thereafter',
                         shadow='prior submitted prompt only plus unknown suffix bound; no forwarding authority',
                         order='alternate F/O by episode and repeat')
    return m


def preflight(server,model):
    require(server.call('/health').get('status')=='ok','server not ready')
    props=server.call('/props')
    settings=props.get('default_generation_settings')
    path=props.get('model_path')
    require(type(props.get('total_slots')) is int and props['total_slots']==1 and
            isinstance(settings,dict) and type(settings.get('n_ctx')) is int and settings['n_ctx']==8192,
            'expected single 8192-context server')
    params=settings.get('params')
    require(isinstance(params,dict) and params.get('speculative.types')=='none' and
            ('speculative' not in settings or settings['speculative'] is False),
            'missing or incompatible non-speculative generation settings')
    require(isinstance(path,str) and path and Path(path).resolve()==model,'server model path mismatch')
    build=props.get('build_info')
    require(isinstance(build,str) and re.fullmatch(r'b[0-9]+-571d0d540',build) is not None,
            'server reported build mismatch')
    require(props.get('endpoint_slots') is True and props.get('is_sleeping') is False,
            'server slots unavailable or server not awake')
    slots=server.call('/slots')
    require(isinstance(slots,list) and len(slots)==1 and isinstance(slots[0],dict),'expected one slot response')
    slot=slots[0]
    require(type(slot.get('id')) is int and slot['id']==0 and type(slot.get('n_ctx')) is int and slot['n_ctx']==8192 and
            slot.get('speculative') is False and slot.get('is_processing') is False,
            'expected idle non-speculative slot 0 with context 8192')
    return dict(total_slots=1,n_ctx=8192,speculative=False,model_path=path,build_info=build,
                speculative_types=params['speculative.types'],slot_id=0,slot_idle_at_preflight=True,
                actual_cache_authority=False)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('exe','shadow-exe','model-file','engine-bin','manifest'):
        p.add_argument('--'+key,type=Path,required=True)
    for key in ('source-tree','engine-revision','server-config'):
        p.add_argument('--'+key,required=True)
    p.add_argument('--output',type=Path)
    p.add_argument('--register-only',action='store_true')
    p.add_argument('--port',type=int,default=8087)
    p.add_argument('--timeout',type=int,default=300)
    p.add_argument('--repeats',type=int,default=2)
    args=p.parse_args()
    require(1<=args.port<=65535 and 1<=args.timeout<=600 and 1<=args.repeats<=4,'invalid limits')
    require(re.fullmatch('[0-9a-f]{40}',args.source_tree) is not None and args.engine_revision=='571d0d540df04f25298d0e159e520d9fc62ed121','unexpected source identity')
    require(0<len(args.server_config)<=512,'missing server configuration')
    exe,shadow_exe,model,engine=(x.resolve(strict=True) for x in (args.exe,args.shadow_exe,args.model_file,args.engine_bin))
    manifest=register(args,exe,shadow_exe,model,engine)
    if args.register_only:
        require(args.output is None,'registration does not run inference')
        replay.write_new(args.manifest,manifest)
        print('Registered sequential corpus:',manifest['corpus_sha256'],'manifest:',replay.digest(manifest))
        return 0
    require(args.output is not None and not args.output.exists(),'new output path required')
    with args.manifest.open('rb') as f:
        raw=f.read(MAX_RESPONSE+1)
    require(len(raw)<=MAX_RESPONSE and replay.canonical(json.loads(raw))==replay.canonical(manifest),'registered manifest mismatch')
    server=Server(args.port,args.timeout)
    observed_server=None
    try:
        observed_server=preflight(server,model)
    except (RuntimeError,OSError,ValueError) as exc:
        report=summarize([], [dict(stage='preflight',type=type(exc).__name__,message=str(exc))],manifest)
    else:
        report=campaign(server,exe,shadow_exe,manifest,model,progress=True)
    report.update(schema='sco-sequential-development-results-v1',manifest_sha256=replay.digest(manifest),
                  utc=datetime.now(timezone.utc).isoformat(),platform=platform.platform(),scope=manifest['scope'],
                  observed_server=observed_server)
    replay.write_new(args.output,report)
    print('Report:',args.output,'completed:',report['completed_requests'],'/',report['planned_requests'],
          'strict gate:',report['quality_gate_pass'],'conditional cache observation gate:',report['cache_observation_gate_pass'])
    return 0 if report['quality_gate_pass'] and report['cache_observation_gate_pass'] else 1


if __name__=='__main__':
    sys.exit(main())
