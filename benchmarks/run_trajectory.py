"""Offline trajectory-cost bounds; capture uses templates/tokenization, never completion."""
import argparse
from pathlib import Path
import json
from types import SimpleNamespace
import sys

import run_replay as replay
import run_sequential as seq
from run_cache import common_prefix
from run_llama import Server, MAX_RESPONSE, integer, native, require, sha

BASE_TREE = 'b170ecb4a97059348a4e74fa3d087f86d5f75d98'
ENGINE = '571d0d540df04f25298d0e159e520d9fc62ed121'
CORPUS = '2779641aef2ac163dde1be8dfd0dd4784e4f95cec3d1a1ba8e656f455b803e9b'
POLICIES = ('full', 'always_eligible', 'cold_only', 'greedy_dominance', 'restoration_reserve')


def read(path):
    with path.open('rb') as f:
        raw = f.read(MAX_RESPONSE+1)
    require(len(raw)<=MAX_RESPONSE, 'input exceeds byte budget')
    def unique(pairs):
        obj = {}
        for k,v in pairs:
            require(k not in obj, 'duplicate JSON key')
            obj[k]=v
        return obj
    obj=json.loads(raw,object_pairs_hook=unique)
    require(isinstance(obj,dict), 'expected JSON object')
    replay.canonical(obj)  # reject non-finite values
    return obj


def check_manifest(m):
    require(m.get('schema')=='sco-sequential-development-manifest-v1' and
            m.get('source_tree_operator')==BASE_TREE and m.get('engine_revision_operator')==ENGINE and
            m.get('corpus_sha256')==CORPUS and replay.digest(m.get('fixtures'))==CORPUS,'historical manifest identity')
    s=m['settings']
    require(type(s['repeats']) is int and 1<=s['repeats']<=4 and s['n_predict']==replay.N_PREDICT and
            s['max_prompt']==replay.MAX_PROMPT and s['arms']==['F','O'],'historical settings mismatch')


def capture(server, exe, manifest):
    rows=[]
    for f in manifest['fixtures']:
        name,idx=f['episode'],f['checkpoint']
        original,_=replay.render(server,f['original'])
        choices={'F':original}
        if f['grants']:
            candidate,_=replay.render(server,f['candidate'])
            gate=native(exe,'assess',name,idx,len(original),len(candidate))
            approved=len(candidate)<len(original)
            require(type(gate.get('approved')) is bool and gate['approved']==approved and
                    gate.get('messages')==f['candidate' if approved else 'original'],'native eligibility mismatch')
            if approved:
                choices['O']=candidate
        rows.append(dict(episode=name,checkpoint=idx,choices=choices))
    return rows


def check_steps(steps):
    require(isinstance(steps,list) and 1<=len(steps)<=256,'trajectory horizon limit')
    for choices in steps:
        require(isinstance(choices,dict) and set(choices) in ({'F'},{'F','O'}),'invalid choices')
        for tokens in choices.values():
            require(isinstance(tokens,list) and 1<=len(tokens)<=replay.MAX_PROMPT and
                    all(integer(t) and t<=2147483647 for t in tokens),'invalid tokens')
        if 'O' in choices:
            require(len(choices['O'])<len(choices['F']),'candidate must save prompt tokens')


def work(prompt,prior,g):
    lo,hi=seq.reuse_bounds(prompt,prior,g)
    return len(prompt)-hi,len(prompt)-lo


def path_cost(steps,path,g):
    require(len(path)==len(steps),'path length')
    lo=hi=0
    prior=None
    for choices,arm in zip(steps,path):
        p=choices[arm]
        a,b=work(p,prior,g)
        lo+=a
        hi+=b
        prior=p
    return (lo,hi)


def choose(choices,prior,policy,g):
    # Only current choices and previous prompt; no horizon or future fixture.
    if 'O' not in choices or policy=='full':
        return 'F'
    if policy=='always_eligible':
        return 'O'
    if policy=='cold_only':
        return 'O' if prior is None else 'F'
    require(policy in ('greedy_dominance','restoration_reserve'),'unknown policy')
    f,o=choices['F'],choices['O']
    reserve=len(f)-common_prefix(f,o) if policy=='restoration_reserve' else 0
    # Heuristic reserve charges the current full-prefix divergence, not a
    # bound on arbitrary future restoration. Ties and uncertainty favor F.
    return 'O' if work(o,prior,g)[1]+reserve<work(f,prior,g)[0] else 'F'


def online(steps,policy,g):
    require(policy in POLICIES,'unknown policy')
    path=[]
    prior=None
    for choices in steps:
        arm=choose(choices,prior,policy,g)
        path.append(arm)
        prior=choices[arm]
    return tuple(path)


def optimal(steps,g,bound):
    """Shortest path through layered DAG; optimizes one interval endpoint."""
    require(bound in (0,1),'unknown bound')
    # State key is previous choice; future transition depends only on prompt.
    # Tie order: cost, number of O, lexicographic path (F before O).
    states={None:(0,0,())}
    previous={None:None}
    for choices in steps:
        nxt={}
        for arm,prompt in choices.items():
            nxt[arm]=min((v[0]+work(prompt,previous[a],g)[bound],v[1]+(arm=='O'),v[2]+(arm,))
                         for a,v in states.items())
        states,previous=nxt,choices
    return min(states.values())[2]


def evaluate(steps,g):
    check_steps(steps)
    require(integer(g) and g<=replay.N_PREDICT,'generated suffix budget')
    paths={p:online(steps,p,g) for p in POLICIES}
    paths.update(oracle_lower=optimal(steps,g,0),oracle_upper=optimal(steps,g,1))
    out={}
    for name,path in paths.items():
        lo,hi=path_cost(steps,path,g)
        transitions=[]
        prior=None
        prev_arm=None
        for i,(choices,arm) in enumerate(zip(steps,path)):
            prompt=choices[arm]
            transitions.append(dict(checkpoint=i,previous_choice=prev_arm,choice=arm,
                                    prompt_tokens=len(prompt),conditional_new_bounds=list(work(prompt,prior,g)),
                                    restoration=prev_arm=='O' and arm=='F'))
            prior,prev_arm=prompt,arm
        out[name]=dict(path=''.join(path),new_tokens_lower=lo,new_tokens_upper=hi,
                       prompt_tokens=sum(len(c[a]) for c,a in zip(steps,path)),candidate_requests=path.count('O'),
                       transitions=transitions)
    return out


def validate_catalog(m,rows):
    require(isinstance(rows,list) and len(rows)==len(m['fixtures']),'catalog coverage')
    for f,r in zip(m['fixtures'],rows):
        require(set(r)=={'episode','checkpoint','choices'} and r['episode']==f['episode'] and
                type(r['checkpoint']) is int and r['checkpoint']==f['checkpoint'],'catalog order')
        check_steps([r['choices']])
        require('O' not in r['choices'] or bool(f['grants']),'ungranted catalog candidate')


def reconcile(m,rows,report):
    """Reconcile old measurements; no claim that reconstructed tokens are the historical arrays."""
    require(type(report.get('quality_gate_pass')) is bool and
            report.get('schema')=='sco-sequential-development-results-v1' and
            report.get('manifest_sha256')==replay.digest(m) and report.get('complete') is True and
            report.get('errors')==[] and report.get('cache_observation_gate_pass') is True,'historical report identity or completeness')
    by={(r['episode'],r['checkpoint']):r['choices'] for r in rows}
    repeats=m['settings']['repeats']
    expected={(name,i,a,j) for name,i in by for a in ('F','O') for j in range(repeats)}
    measured={}
    for r in report['rows']:
        require(type(r['checkpoint']) is int and type(r['repeat']) is int,'row index type')
        key=(r['episode'],r['checkpoint'],r['arm'],r['repeat'])
        require(key in expected and key not in measured,'historical row identity')
        measured[key]=r
    require(set(measured)==expected and report['completed_requests']==report['planned_requests']==len(expected),'historical row coverage')
    totals={}
    for a in ('F','O'):
        count=prompt_total=processed_total=cached_total=0
        for name in replay.EPISODES:
            for j in range(repeats):
                prior=None
                g=0
                for i in range(len(replay.CHECKPOINT_LENGTHS[name])):
                    r=measured[name,i,a,j]
                    choices=by[name,i]
                    used='O' if a=='O' and 'O' in choices else 'F'
                    p=choices[used]
                    require(r['approved'] is (used=='O') and r['cache_requested'] is (i>0),'historical approval/cache mismatch')
                    require(all(integer(r[k]) for k in ('tokens','original_tokens','cached_tokens','processed_tokens','generated_tokens')) and
                            r['tokens']==len(p) and r['original_tokens']==len(choices['F']) and
                            r['processed_tokens']>0 and r['cached_tokens']+r['processed_tokens']==len(p) and
                            0<r['generated_tokens']<replay.N_PREDICT,'historical token accounting mismatch')
                    bounds=seq.reuse_bounds(p,prior,g)
                    require(r['conditional_cached_bounds']==bounds and bounds[0]<=r['cached_tokens']<=bounds[1] and
                            r['conditional_cache_consistent'] is True,'historical cache interval mismatch')
                    prior,g=p,r['generated_tokens']
                    count+=1
                    prompt_total+=r['tokens']; processed_total+=r['processed_tokens']; cached_total+=r['cached_tokens']
        totals[a]=dict(requests=count,prompt_tokens=prompt_total,processed_tokens=processed_total,cached_tokens=cached_total)
        require(all(report['arms'][a][k]==v for k,v in totals[a].items()),'historical aggregate mismatch')
    return totals


def analyze(m,catalog,report):
    check_manifest(m)
    require(catalog.get('schema')=='sco-trajectory-token-catalog-v1' and catalog.get('manifest_sha256')==replay.digest(m) and
            catalog.get('rows_sha256')==replay.digest(catalog.get('rows')),'token catalog identity')
    rows=catalog['rows']
    validate_catalog(m,rows)
    measured=reconcile(m,rows,report)
    episodes=[]
    # Full generation budget, not observed lengths borrowed from other paths.
    g=replay.N_PREDICT
    for name in replay.EPISODES:
        steps=[r['choices'] for r in rows if r['episode']==name]
        episodes.append(dict(episode=name,policies=evaluate(steps,g)))
    totals={}
    for p in episodes[0]['policies']:
        totals[p]={k:sum(e['policies'][p][k] for e in episodes) for k in
                   ('new_tokens_lower','new_tokens_upper','prompt_tokens','candidate_requests')}
    # Only non-overlapping independent intervals justify a conditional ordering.
    base=totals['full']
    for p,v in totals.items():
        v['upper_model_delta_vs_full']=v['new_tokens_upper']-base['new_tokens_upper']
        same_path=all(e['policies'][p]['path']==e['policies']['full']['path'] for e in episodes)
        v['conditional_delta_interval_vs_full']=[0,0] if same_path else [v['new_tokens_lower']-base['new_tokens_upper'],v['new_tokens_upper']-base['new_tokens_lower']]
    return dict(schema='sco-trajectory-development-results-v1',manifest_sha256=replay.digest(m),
                historical_report_sha256=replay.digest(report),catalog_sha256=replay.digest(catalog),
                evaluator_sha256=sha(Path(__file__)),scope='conditional offline planning on teacher-forced development corpus; no inference or live dispatch',
                historical_measured=measured,historical_repeats=m['settings']['repeats'],modeled_repeats=1,
                generation_suffix_budget=g,actual_cache_authority=False,live_cache_aware_qualified=False,
                historical_quality_gate_pass=report['quality_gate_pass'],episodes=episodes,policies=totals)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--manifest',type=Path,required=True)
    p.add_argument('--historical-report',type=Path,required=True)
    p.add_argument('--catalog',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('--capture',action='store_true')
    for k in ('exe','shadow-exe','model-file','engine-bin'):
        p.add_argument('--'+k,type=Path)
    p.add_argument('--port',type=int,default=8087)
    p.add_argument('--timeout',type=int,default=30)
    a=p.parse_args()
    require(not a.output.exists(),'new analysis output required')
    m,report=read(a.manifest),read(a.historical_report)
    check_manifest(m)
    require(report.get('manifest_sha256')==replay.digest(m) and report.get('complete') is True,
            'historical report identity or completeness')
    if a.capture:
        require(not a.catalog.exists() and a.catalog.resolve()!=a.output.resolve(),'new distinct catalog required')
        require(all(x is not None for x in (a.exe,a.shadow_exe,a.model_file,a.engine_bin)) and
                1<=a.port<=65535 and 1<=a.timeout<=600,'capture arguments')
        exe,shadow,model,engine=(x.resolve(strict=True) for x in (a.exe,a.shadow_exe,a.model_file,a.engine_bin))
        s=m['settings']
        # Recreate the v0.8.7 registration using the original binaries, runner
        # and operator settings. No new version substitution or stale grants.
        args=SimpleNamespace(source_tree=BASE_TREE,engine_revision=ENGINE,server_config=s['server_config_operator'],
                             port=s['port'],timeout=s['timeout'],repeats=s['repeats'])
        require(a.port==s['port'] and replay.canonical(seq.register(args,exe,shadow,model,engine))==replay.canonical(m),'historical registration mismatch')
        server=Server(a.port,a.timeout)
        before=seq.preflight(server,model)
        rows=capture(server,exe,m)
        require(seq.preflight(server,model)==before,'server preflight changed')
        catalog=dict(schema='sco-trajectory-token-catalog-v1',manifest_sha256=replay.digest(m),rows_sha256=replay.digest(rows),
                     observed_server=before,rows=rows)
        result=analyze(m,catalog,report)
        replay.write_new(a.catalog,catalog)
    else:
        require(all(x is None for x in (a.exe,a.shadow_exe,a.model_file,a.engine_bin)),'offline mode accepts no capture binaries')
        catalog=read(a.catalog)
        result=analyze(m,catalog,report)
    replay.write_new(a.output,result)
    print('Trajectory analysis:',a.output,'episodes:',len(result['episodes']),'completion requests: 0')
    print(json.dumps(result['policies'],indent=2))
    return 0


if __name__=='__main__':
    sys.exit(main())
