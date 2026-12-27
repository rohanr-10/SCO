"""D6b-b2 bounded final development comparison; no production dispatch authority."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import time

import run_projection_expanded as ex
import run_projection_inference as inf
import run_projection_restoration as audit
from run_trajectory import read
from run_cache import common_prefix
from run_llama import Server, require, sha, integer

BASE = 'ae610d881b1610265fc7611d60d52d2f7d0fbcf7'
ARMS = ('full', 'simple_dedup', 'gated')
RUNNERS = (*audit.RUNNERS, 'run_projection_restoration.py', 'run_projection_expanded.py')


def registration(report, exe, engine, model):
    c = report['configuration']
    require(c['source_tree_operator'] == BASE and c['engine_revision_operator'] == ex.adapter.ENGINE and
            c['model_sha256'] == ex.adapter.MODEL_SHA == sha(model) and
            c['template_date'] == ex.adapter.DATE and c['registry_digest'] == ex.REGISTRY_SHA and
            c['generated_suffix_bound'] == ex.tr.G and
            c['tokenization'] == dict(add_special=False, parse_special=True, with_pieces=False),
            'historical configuration mismatch')
    require(c['exe_sha256'] == sha(exe) and c['engine_sha256'] == sha(engine) and
            set(c['runner_files']) == set(RUNNERS) and
            all(c['runner_files'][n] == sha(Path(__file__).with_name(n)) for n in RUNNERS),
            'historical file identity mismatch')
    return c


class Recorded(audit.RecordedTransport):
    def __init__(self, report):
        self.prompts, self.tokens = {}, {}
        require(type(report['rows']) is list and len(report['rows']) == len(ex.CASES)*ex.STEPS,
                'historical row count')
        for r in report['rows']:
            manifests = dict(full=r['fixture']['full'], simple_dedup=r['dedup']['candidate'],
                             original=r['fixture']['original'], candidate=r['fixture']['candidate'])
            require(set(r['renders']) == set(manifests), 'historical render keys')
            for key, messages in manifests.items():
                value = r['renders'][key]
                require(type(messages) is list and 0 < len(messages) <= 3*ex.STEPS and
                        set(value) == {'prompt','tokens'} and type(value['prompt']) is str and
                        0 < len(value['prompt']) <= 16384 and type(value['tokens']) is list and
                        0 < len(value['tokens']) <= ex.replay.MAX_PROMPT and
                        all(integer(t) and t <= 2147483647 for t in value['tokens']), 'historical bounds')
                wire = ex.replay.canonical([dict(role=m['role'],content=m['content']) for m in messages])
                require(self.prompts.setdefault(wire,value['prompt']) == value['prompt'] and
                        self.tokens.setdefault(value['prompt'],value['tokens']) == value['tokens'], 'historical render drift')


def validate(report, exe):
    require(report.get('schema') == 'sco-projection-expanded-shadow-v1' and
            report.get('completion_requests') == 0 and report.get('actual_cache_authority') is False and
            report.get('live_cache_aware_qualified') is False, 'historical scope')
    require(audit.same(ex.capture(Recorded(report),exe,report['configuration']),report), 'historical replay mismatch')


def worst_suffix(original, candidate, prior, g):
    """Exact adversarial witness within the registered hypothetical suffix family."""
    bounds = audit.coupled_delta(original,candidate,prior,g)
    suffixes = {()}
    for prompt in (original,candidate):
        if prompt[:len(prior)] == prior:
            tail = prompt[len(prior):len(prior)+g]
            suffixes.update(tuple(tail[:i]) for i in range(1,len(tail)+1))
    def delta(suffix):
        resident = prior+list(suffix)
        def work(p): return len(p)-min(common_prefix(p,resident),len(p)-1)
        return work(candidate)-work(original)
    witness = min(suffixes,key=lambda s:(-delta(s),len(s),s))
    require(delta(witness) == bounds[1], 'suffix witness mismatch')
    return bounds,list(witness)


def counterexamples(report, exe):
    witnesses=[]; prior=[]
    for r in report['rows']:
        if r['checkpoint']==0: prior=[]
        if r['gate']['conditional_candidate']:
            o,c=(r['renders'][k]['tokens'] for k in ('original','candidate'))
            bounds,suffix=worst_suffix(o,c,prior,ex.tr.G)
            require(bounds==r['local_delta'],'recorded bounds mismatch')
            if bounds[1]>0:
                resident=prior+suffix
                g=ex.tr.expected_gate(r['fixture'],r['checkpoint'],o,c,resident)
                require(not g['conditional_candidate'],'costlier candidate accepted')
                require(ex.native(exe,report['registry'][r['case']],r['path'],report['binding'],[o,c,resident]) ==
                        dict(fixture=r['fixture'],gate=g),'native counterexample mismatch')
                require(g['candidate_new']-g['original_new']==bounds[1],'counterexample work mismatch')
                witnesses.append(dict(case=r['case'],checkpoint=r['checkpoint'],suffix=suffix,
                    candidate_extra_new_tokens=bounds[1],native_rejected=True,actual_residency=False,
                    original_new=g['original_new'],candidate_new=g['candidate_new']))
        prior=r['renders'][r['selected']]['tokens']
    return witnesses


def baseline(episode, step, dedup):
    """Direct retain-all or typed exact dedup; no native planner or gate."""
    visible=[]; seen=set(); identity={}
    for i,row in enumerate(episode[:step+1]):
        mode,scope,version,auth,text,question,_=row
        first=('system',ex.SYSTEM) if not i else ('assistant',episode[i-1][6])
        visible.append(dict(id=3*i+1,role=first[0],content=first[1]))
        key=(scope,version,auth,text)
        if dedup and mode!='P':
            require(identity.setdefault((scope,version),text)==text,'snapshot identity collision')
        if not (dedup and mode=='A' and key in seen):
            visible.append(dict(id=3*i+2,role='user',content=text))
        if dedup and mode=='A': seen.add(key)
        visible.append(dict(id=3*i+3,role='user',content=question))
    return visible


def prepare(server, report, exe):
    """Measure per-arm bridge preparation independently; excludes replay audit.
    Same checked renderer for each arm; native process startup/replay is included.
    Not a production native-core microbenchmark.
    """
    renderer=ex.Renderer(server,report['configuration']['template_date'])
    rows=[]; prior=[]
    for r in report['rows']:
        step=r['checkpoint']; episode=report['registry'][r['case']]
        if step==0: prior=[]
        # Rotate timing order; never treat timings as independent samples.
        offset=(ex.CASES.index(r['case'])+step)%len(ARMS)
        for arm in ARMS[offset:]+ARMS[:offset]:
            start=time.perf_counter_ns()
            if arm=='gated':
                f=ex.native(exe,episode,r['path'],report['binding'])['fixture']
                require(f==r['fixture'],'native fixture drift')
                manifests={'original':f['original'],'candidate':f['candidate']}
            else:
                m=baseline(episode,step,arm=='simple_dedup')
                require(m==(r['fixture']['full'] if arm=='full' else r['dedup']['candidate']), 'baseline drift')
                manifests={arm:m}
            manifest_end=time.perf_counter_ns()
            renders={}
            for k,m in manifests.items():
                match=next((n for n in renders if manifests[n]==m),None)
                renders[k]=renders[match] if match is not None else renderer.render(m)
                require(renders[k]==r['renders'][k],'live token recapture mismatch')
            render_end=time.perf_counter_ns()
            if arm=='gated':
                result=ex.native(exe,episode,r['path'],report['binding'],
                                 [renders['original']['tokens'],renders['candidate']['tokens'],prior])
                require(result==dict(fixture=f,gate=r['gate']),'live gate mismatch')
            end=time.perf_counter_ns()
            rows.append(dict(case=r['case'],checkpoint=step,arm=arm,
                manifest_ms=(manifest_end-start)/1e6,render_ms=(render_end-manifest_end)/1e6,
                gate_ms=(end-render_end)/1e6,preparation_ms=(end-start)/1e6))
        prior=r['renders'][r['selected']]['tokens']
    require(renderer.bos==report['bos_present'],'BOS mismatch')
    return rows


def schedule(report):
    jobs=[]
    for j,case in enumerate(ex.CASES):
        rows=[r for r in report['rows'] if r['case']==case]
        require([r['checkpoint'] for r in rows]==list(range(ex.STEPS)),'checkpoint order')
        shared=all(r['renders']['simple_dedup']==r['renders'][r['selected']] for r in rows)
        arms=[('full',),('simple_dedup','gated')] if shared else [(a,) for a in ARMS]
        # Alternating pair order; three-arm case rotates order.
        k=j%len(arms); arms=arms[k:]+arms[:k]
        for aliases in arms:
            prompts=[audit.tokens(r,aliases[0]) for r in rows]
            jobs.append(dict(case=case,arms=aliases,prompts=prompts,expected=[r['expected'] for r in rows],
                             seeds=[8401+j*ex.STEPS+i for i in range(ex.STEPS)]))
    require(108<=sum(len(j['prompts']) for j in jobs)<=162,'request budget')
    return jobs


def score(answer,expected,stop):
    # Secondary rubric frozen before inference. Only one optional terminal period.
    a=answer.strip().casefold(); e=expected.casefold()
    return (stop!='limit' and a==e,stop!='limit' and a in (e,e+'.'))


def summary(rows, attempts, errors, planned, preparation):
    result=dict(planned_requests=planned,attempted_requests=attempts,completed_requests=len(rows),
                complete=attempts==len(rows)==planned and not errors,
                actual_cache_authority=False,live_cache_aware_qualified=False)
    if not result['complete']: return result
    paired={a:{(r['case'],r['checkpoint']):r for r in rows if a in r['arms']} for a in ARMS}
    keys={(case,i) for case in ex.CASES for i in range(ex.STEPS)}
    require(all(set(paired[a])==keys for a in ARMS),'paired result coverage')
    require(len(preparation)==len(keys)*len(ARMS) and
            {(p['case'],p['checkpoint'],p['arm']) for p in preparation}=={(*k,a) for k in keys for a in ARMS},
            'preparation coverage')
    for a in ARMS:
        rr=list(paired[a].values()); prep=[p for p in preparation if p['arm']==a]
        result[a]=dict(**inf.totals(rr),period_tolerant_correct=sum(r['period_correct'] for r in rr),
                       preparation_ms=sum(p['preparation_ms'] for p in prep),
                       manifest_ms=sum(p['manifest_ms'] for p in prep),render_ms=sum(p['render_ms'] for p in prep),
                       gate_ms=sum(p['gate_ms'] for p in prep),
                       new_strict_errors_vs_full=sum(paired['full'][k]['correct'] and not paired[a][k]['correct'] for k in keys),
                       new_period_errors_vs_full=sum(paired['full'][k]['period_correct'] and not paired[a][k]['period_correct'] for k in keys))
    result['shared_inference_requests']=sum(len(r['arms'])==2 for r in rows)
    result['cache_bound_violations']=sum(not r['within_conditional_bounds'] for r in rows)
    result['strict_differences_vs_dedup']=sum(paired['simple_dedup'][k]['correct']!=paired['gated'][k]['correct'] for k in keys)
    result['new_strict_errors_vs_dedup']=sum(paired['simple_dedup'][k]['correct'] and not paired['gated'][k]['correct'] for k in keys)
    result['gated_processed_delta_vs_dedup']=result['gated']['processed_tokens']-result['simple_dedup']['processed_tokens']
    # Report a diagnostic sum, NOT measured end-to-end latency; prep occurred separately.
    for a in ARMS: result[a]['separate_phase_sum_ms']=result[a]['preparation_ms']+result[a]['completion_wall_ms']
    # Predeclared development decision; never grants production dispatch.
    if result['shared_inference_requests']==len(keys):
        result['distinct_optimizer_decision']='no_go_identical_paths'
    elif (result['cache_bound_violations'] or result['new_strict_errors_vs_dedup'] or
          result['gated']['new_strict_errors_vs_full'] or result['gated_processed_delta_vs_dedup']>=0):
        result['distinct_optimizer_decision']='no_go_development_gate'
    else:
        result['distinct_optimizer_decision']='conditional_independent_review_only'
    return result


def campaign(server,jobs,model,preparation,progress=False):
    rows=[]; errors=[]; attempts=0; planned=sum(len(j['prompts']) for j in jobs)
    for job in jobs:
        prior=None; generated=0
        for i,tokens in enumerate(job['prompts']):
            where=dict(case=job['case'],arms=list(job['arms']),checkpoint=i); attempts+=1
            try:
                r=inf.completion(server,tokens,job['seeds'][i],i>0,model)
                bounds=ex.seq.reuse_bounds(tokens,prior,generated)
                correct,period=score(r['answer'],job['expected'][i],r['stop_type'])
                r.update(where,expected=job['expected'][i],seed=job['seeds'][i],token_digest=ex.replay.digest(tokens),
                         conditional_cache_bounds=bounds,within_conditional_bounds=bounds[0]<=r['cached_tokens']<=bounds[1],
                         correct=correct,period_correct=period)
                rows.append(r); prior=tokens; generated=r['generated_tokens']
            except Exception as exc:
                errors.append(dict(where,error_type=type(exc).__name__,message=str(exc)[:2048]))
                return dict(rows=rows,errors=errors,summary=summary(rows,attempts,errors,planned,preparation))
        if progress: print('Completed:',job['case'],','.join(job['arms']),len(rows),'/',planned,flush=True)
    return dict(rows=rows,errors=errors,summary=summary(rows,attempts,errors,planned,preparation))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('historical','exe','model-file','engine-bin','output'): p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--source-tree',required=True); p.add_argument('--engine-revision',required=True)
    p.add_argument('--port',type=int,default=8087); p.add_argument('--timeout',type=int,default=300)
    p.add_argument('--exclusive-server',action='store_true'); a=p.parse_args()
    require(a.exclusive_server and len(a.source_tree)==40 and all(c in '0123456789abcdef' for c in a.source_tree) and
            a.engine_revision==ex.adapter.ENGINE and 1<=a.port<=65535 and 1<=a.timeout<=300 and
            not a.output.exists(),'invalid registration')
    historical,exe,model,engine=(x.resolve(strict=True) for x in (a.historical,a.exe,a.model_file,a.engine_bin))
    historical_hash=sha(historical); report=read(historical); c=registration(report,exe,engine,model)
    runner_files=[Path(__file__),Path(inf.__file__)]
    runner_hashes={p.name:sha(p) for p in runner_files}
    validate(report,exe); witnesses=counterexamples(report,exe)
    server=Server(a.port,a.timeout); observed=ex.seq.preflight(server,model)
    require(observed==c['observed_server'],'historical server drift')
    prep=prepare(server,report,exe); jobs=schedule(report)
    require(ex.seq.preflight(server,model)==observed,'preflight drift')
    result=campaign(server,jobs,model,prep,True)
    try:
        require(ex.seq.preflight(server,model)==observed and registration(report,exe,engine,model)==c and
                sha(historical)==historical_hash and {p.name:sha(p) for p in runner_files}==runner_hashes,'postflight drift')
    except Exception as exc:
        result['errors'].append(dict(phase='postflight',error_type=type(exc).__name__,message=str(exc)[:2048]))
        result['summary']=summary(result['rows'],result['summary']['attempted_requests'],result['errors'],
                                  result['summary']['planned_requests'],prep)
    result.update(schema='sco-projection-final-development-v1',historical_sha256=historical_hash,
                  historical_digest=ex.replay.digest(report),source_tree_operator=a.source_tree,
                  engine_revision_operator=a.engine_revision,runner_hashes=runner_hashes,observed_server=observed,
                  historical_configuration=c,preparation=prep,conditional_counterexamples=witnesses,
                  settings=dict(teacher_forced=True,precomputed_paths=True,exclusive_server_operator=True,
                                separate_preparation_measurement=True,temperature=0,n_predict=inf.N_PREDICT,
                                period_tolerance='one optional terminal period; no length stop',cache_authority=False))
    result['summary']['conditional_counterexamples']=len(witnesses)
    ex.replay.write_new(a.output,result)
    print(json.dumps(result['summary'],indent=2)); print('Results:',a.output)
    return 0 if result['summary']['complete'] else 1


if __name__=='__main__':
    try: sys.exit(main())
    except (RuntimeError,OSError,ValueError,KeyError,TypeError,subprocess.SubprocessError) as exc:
        print(f'Final comparison rejected: {exc}',file=sys.stderr); sys.exit(1)
