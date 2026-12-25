"""Registered cold F/O/T/D development comparison; not a production optimizer."""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import platform
import re
import statistics
import sys
import time
import run_replay as replay
from run_llama import Server, require, sha, MAX_RESPONSE

ARMS = ('F', 'O', 'T', 'D')
ORDERS = (('F','O','D','T'), ('O','T','F','D'), ('T','D','O','F'), ('D','F','T','O'))
POLICY = {'tail':4, 'T':'oldest completed user block plus following assistant block; preserve original tail; stop at or below target or exhaustion',
          'D':'earlier exact user role/kind/content duplicates outside original tail; keep latest',
          'target':'rendered registered SCO candidate count, capped at full; full on no grants or candidate rejection; target render charged to T',
          'fallback':'full on candidate render rejection', 'diagnostic':'strict or yes/no with one terminal period', 'order':ORDERS}


def dedup(messages):
    seen, kept = set(), []
    for i in range(len(messages)-1,-1,-1):
        m=messages[i]
        key=(m['role'],m['kind'],m['content'])
        if m['role']!='user' or i>=len(messages)-4 or key not in seen:
            kept.append(m)
        seen.add(key)
    return list(reversed(kept))


def oldest_turn(messages, protected):
    i=0
    while i<len(messages):
        if messages[i]['role']!='user':
            i+=1
            continue
        j=i
        while j<len(messages) and messages[j]['role']=='user':
            j+=1
        k=j
        while k<len(messages) and messages[k]['role']=='assistant':
            k+=1
        if k>j and k<len(messages) and not any(m['id'] in protected for m in messages[i:k]):
            return messages[:i]+messages[k:]
        i=k
    return None


def format_match(answer,expected):
    a,e=answer.strip().casefold(),expected.casefold()
    return a==e or (e in ('yes','no') and a==e+'.')


def request(server,exe,fixture,arm,seed,model=None):
    require(arm in ARMS,'unknown comparative arm')
    start=time.perf_counter_ns()
    full=fixture['original']
    removed=[]
    target=None
    target_ms=candidate_ms=0.0
    target_reason=None
    if arm in ('F','O'):
        row=replay.request(server,exe,fixture,arm,seed,model)
        if row['approved']:
            removed=[g[0] for g in fixture['grants']]
    else:
        original,original_ms=replay.render(server,full)
        forwarded,retained=original,full
        reason='no_reduction'
        protected={m['id'] for m in full[-4:]}
        protected.update(m['id'] for m in full if m['role'] in ('system','developer'))
        protected.add(next(m['id'] for m in reversed(full) if m['role']=='user'))
        if arm=='T':
            target=len(original)
            target_reason='full_no_grants'
            if fixture['grants']:
                t=time.perf_counter_ns()
                try:
                    tokens,_=replay.render(server,fixture['candidate'])
                    target=min(len(original),len(tokens))
                    target_reason='registered_candidate' if target<len(original) else 'full_no_savings'
                except (RuntimeError,OSError,ValueError):
                    target_reason='full_candidate_render_rejected'
                target_ms=(time.perf_counter_ns()-t)/1e6
        t=time.perf_counter_ns()
        try:
            if arm=='D':
                proposal=dedup(full)
                if proposal!=full:
                    tokens,_=replay.render(server,proposal)
                    if len(tokens)<len(original):
                        forwarded,retained,reason=tokens,proposal,'reduced'
            else:
                proposal=full
                while len(forwarded)>target:
                    proposal=oldest_turn(proposal,protected)
                    if proposal is None:
                        reason='budget_unreachable' if retained==full else 'reduced_budget_unreachable'
                        break
                    tokens,_=replay.render(server,proposal)
                    if len(tokens)<len(forwarded):
                        forwarded,retained,reason=tokens,proposal,'reduced'
        except (RuntimeError,OSError,ValueError):
            forwarded,retained,reason=original,full,'candidate_render_rejected'
        candidate_ms=(time.perf_counter_ns()-t)/1e6
        ids={m['id'] for m in retained}
        require(protected<=ids and retained==[m for m in full if m['id'] in ids],'baseline partition violation')
        removed=[m['id'] for m in full if m['id'] not in ids]
        row=replay.complete(server,forwarded,fixture['expected'],seed,model)
        row.update(episode=fixture['episode'],checkpoint=fixture['checkpoint'],arm=arm,approved=False,reason=reason,
                   original_tokens=len(original),original_render_ms=original_ms,candidate_render_ms=candidate_ms,
                   native_prepare_ms=0.0,native_gate_ms=0.0,total_request_ms=(time.perf_counter_ns()-start)/1e6)
    obligations=set(fixture['pins'])|{d[1] for d in fixture['dependencies']}|{g[1] for g in fixture['grants']}
    row.update(removed_sources=removed,lost_declared_obligations=sorted(obligations.intersection(removed)),
               outside_registered_grants=sorted(set(removed)-{g[0] for g in fixture['grants']}),
               format_diagnostic_match=format_match(row['answer'],fixture['expected']),target_tokens=target,target_reason=target_reason,
               target_render_ms=target_ms,target_delta_tokens=None if target is None else row['tokens']-target)
    return row


def p95(values):
    return sorted(values)[(95*len(values)+99)//100-1]


def summarize(rows,errors,planned,fixtures,repeats):
    complete=not errors and len(rows)==planned
    out=dict(planned_requests=planned,completed_requests=len(rows),complete=complete,
             quality_gate_pass=complete and all(r['exact_match'] for r in rows),rows=rows,errors=errors)
    if not complete:
        return out
    keys={(f['episode'],f['checkpoint'],i) for f in fixtures for i in range(repeats)}
    by={a:{(r['episode'],r['checkpoint'],r['repeat']):r for r in rows if r['arm']==a} for a in ARMS}
    require(all(set(v)==keys for v in by.values()) and len(keys)*len(ARMS)==planned,'pair identity mismatch')
    full=by['F']
    out['arms']={}
    out['episode_trajectories']=[]
    for a in ARMS:
        arm=by[a]
        values=list(arm.values())
        lat=[r['total_request_ms'] for r in values]
        paired={}
        for metric in ('exact_match','format_diagnostic_match'):
            paired[metric]=dict(both_correct=sum(full[k][metric] and arm[k][metric] for k in keys),
                new_errors=sum(full[k][metric] and not arm[k][metric] for k in keys),
                corrected_errors=sum(not full[k][metric] and arm[k][metric] for k in keys),
                both_wrong=sum(not full[k][metric] and not arm[k][metric] for k in keys))
        changes=[]
        for episode,i in sorted({(k[0],k[2]) for k in keys}):
            f=sum(r['total_request_ms'] for k,r in full.items() if k[0]==episode and k[2]==i)
            o=sum(r['total_request_ms'] for k,r in arm.items() if k[0]==episode and k[2]==i)
            require(f>0,'zero baseline duration')
            changes.append(100*(1-o/f))
            out['episode_trajectories'].append(dict(episode=episode,repeat=i,arm=a,F_total_ms=f,arm_total_ms=o))
        out['arms'][a]=dict(requests=len(values),strict_correct=sum(r['exact_match'] for r in values),
            format_diagnostic_correct=sum(r['format_diagnostic_match'] for r in values),paired_vs_F=paired,
            total_tokens=sum(r['tokens'] for r in values),pooled_token_reduction_pct=100*(1-sum(r['tokens'] for r in values)/sum(r['tokens'] for r in full.values())),
            reduced_requests=sum(r['tokens']<r['original_tokens'] for r in values),approved=sum(r['approved'] for r in values),
            obligation_loss_requests=sum(bool(r['lost_declared_obligations']) for r in values),outside_grant_requests=sum(bool(r['outside_registered_grants']) for r in values),
            render_rejections=sum(r['reason'].startswith('candidate_render_rejected') for r in values),total_request_ms=sum(lat),
            aggregate_latency_reduction_pct=100*(1-sum(lat)/sum(r['total_request_ms'] for r in full.values())),request_p95_ms=p95(lat),
            request_median_ms=statistics.median(lat),median_paired_trajectory_reduction_pct=statistics.median(changes),
            T_budget_misses=sum(r['target_delta_tokens'] is not None and r['target_delta_tokens']>0 for r in values))
    out['T_actual_O_token_mismatches']=sum(by['T'][k]['target_tokens']!=by['O'][k]['tokens'] for k in keys)
    return out


def campaign(server,exe,manifest,model=None):
    fixtures,repeats=manifest['fixtures'],manifest['settings']['repeats']
    rows,errors=[],[]
    planned=len(fixtures)*repeats*len(ARMS)
    for i in range(repeats):
        for j,name in enumerate(replay.EPISODES):
            for arm in ORDERS[(i+j)%4]:
                for fixture in (f for f in fixtures if f['episode']==name):
                    try:
                        rows.append(dict(request(server,exe,fixture,arm,8401+i,model),repeat=i))
                    except Exception as exc:
                        errors.append(dict(episode=name,checkpoint=fixture['checkpoint'],arm=arm,repeat=i,type=type(exc).__name__,message=str(exc)))
                        return summarize(rows,errors,planned,fixtures,repeats)
    return summarize(rows,errors,planned,fixtures,repeats)


def register(args,exe,model,engine):
    m=replay.register(args,exe,model,engine)
    m.update(schema='sco-comparative-development-manifest-v1',runner_sha256=sha(Path(__file__)),replay_sha256=sha(Path(replay.__file__)),policy=POLICY)
    require(m['corpus_sha256']=='2779641aef2ac163dde1be8dfd0dd4784e4f95cec3d1a1ba8e656f455b803e9b','corpus identity mismatch')
    m['settings']['arms']=list(ARMS)
    return m


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ('exe','model-file','engine-bin','manifest'):
        p.add_argument('--'+arg,type=Path,required=True)
    for arg in ('source-tree','engine-revision','server-config'):
        p.add_argument('--'+arg,required=True)
    p.add_argument('--register-only',action='store_true')
    p.add_argument('--output',type=Path)
    p.add_argument('--port',type=int,default=8087)
    p.add_argument('--timeout',type=int,default=300)
    p.add_argument('--repeats',type=int,default=1)
    args=p.parse_args()
    require(1<=args.port<=65535 and 1<=args.timeout<=600 and 1<=args.repeats<=4,'invalid limits')
    require(re.fullmatch('[0-9a-f]{40}',args.source_tree) is not None and args.engine_revision=='571d0d540df04f25298d0e159e520d9fc62ed121','unexpected source identity')
    require(bool(args.server_config) and len(args.server_config)<=512,'missing server configuration')
    exe,model,engine=(p.resolve(strict=True) for p in (args.exe,args.model_file,args.engine_bin))
    manifest=register(args,exe,model,engine)
    if args.register_only:
        require(args.output is None,'registration does not run inference')
        replay.write_new(args.manifest,manifest)
        print('Registered comparative corpus:',manifest['corpus_sha256'],'manifest:',replay.digest(manifest))
        return 0
    require(args.output is not None and not args.output.exists(),'new output path required')
    with args.manifest.open('rb') as f:
        raw=f.read(MAX_RESPONSE+1)
    require(len(raw)<=MAX_RESPONSE and replay.canonical(json.loads(raw))==replay.canonical(manifest),'registered manifest mismatch')
    server=Server(args.port,args.timeout)
    require(server.call('/health').get('status')=='ok','server not ready')
    report=campaign(server,exe,manifest,model)
    report.update(schema='sco-comparative-development-results-v1',manifest_sha256=replay.digest(manifest),utc=datetime.now(timezone.utc).isoformat(),platform=platform.platform(),scope='cold teacher-forced development comparison; not independent qualification')
    replay.write_new(args.output,report)
    print('Report:',args.output,'completed:',report['completed_requests'],'/',report['planned_requests'],'strict exact gate:',report['quality_gate_pass'])
    return 0 if report['quality_gate_pass'] else 1


if __name__=='__main__':
    sys.exit(main())
