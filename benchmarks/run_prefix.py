"""Bounded authored-grant subset feasibility; template/tokenize only, no completion."""
import argparse
from datetime import date
import re
from pathlib import Path
from types import SimpleNamespace
import sys
import json

import run_replay as replay
import run_sequential as seq
import run_trajectory as tr
from run_cache import common_prefix
from run_llama import Server, native, require, integer, duration, sha, MAX_RESPONSE

MAX_GRANTS = 4
MAX_SUBSETS = 128
MAX_STEPS = 256


MONTHS = ('Jan','Feb','Mar','Apr','May','Jun','Jul','Aug','Sep','Oct','Nov','Dec')


def validate_template_date(value):
    match = re.fullmatch(r'([0-9]{2}) ([A-Za-z]{3}) ([0-9]{4})', value) if isinstance(value,str) else None
    require(match is not None and match[2] in MONTHS, 'template date must be DD Mon YYYY (English)')
    try:
        date(int(match[3]),MONTHS.index(match[2])+1,int(match[1]))
    except ValueError:
        require(False,'invalid template calendar date')
    return value


class DatePinnedServer:
    """Pin the template input; never rewrite prompt text or token arrays."""
    def __init__(self, server, template_date):
        self.server = server
        self.template_date = validate_template_date(template_date)

    def call(self, path, payload=None):
        if path == '/apply-template':
            require(isinstance(payload,dict) and 'chat_template_kwargs' not in payload,
                    'unexpected template input override')
            payload = dict(payload,chat_template_kwargs={'date_string':self.template_date})
        return self.server.call(path,payload)


def masks(fixture):
    n = len(fixture['grants'])
    require(n <= MAX_GRANTS, 'grant subset budget exceeded')
    return range(1, 1 << n)


def verify_subset(exe, fixture, mask):
    require(type(mask) is int and mask in masks(fixture), 'invalid subset mask')
    name, index = fixture['episode'], fixture['checkpoint']
    selected = [g for i, g in enumerate(fixture['grants']) if mask & (1 << i)]
    removed = {g[0] for g in selected}
    candidate = [m for m in fixture['original'] if m['id'] not in removed]
    row = native(exe, 'emit_subset', name, index, mask)
    require(duration(row.pop('compile_us', None)), 'invalid subset compile timing')
    require(replay.canonical(row) == replay.canonical(dict(fixture, grants=selected, candidate=candidate)),
            'subset changed registered metadata or source partition')
    retained = {m['id'] for m in candidate}
    require(all(m['id'] in retained for m in fixture['original'] if m['role'] != 'user') and
            all(m['id'] in retained for m in fixture['original'][-4:]) and
            all(p in retained for p in fixture['pins']) and
            all(d[1] in retained for d in fixture['dependencies']) and
            all(g[1] in retained for g in selected), 'subset removed required source')
    return selected, candidate


def capture(server, exe, manifest, old_rows):
    require(sum(len(masks(f)) for f in manifest['fixtures']) <= MAX_SUBSETS, 'campaign subset budget exceeded')
    require(replay.canonical(replay.corpus(exe)) == replay.canonical(manifest['fixtures']), 'new native registry mismatch')
    tr.validate_catalog(manifest, old_rows)
    rows = []
    for f, old in zip(manifest['fixtures'], old_rows):
        full, _ = replay.render(server, f['original'])
        require(full == old['choices']['F'], f"recaptured original token mismatch: {f['episode']}/{f['checkpoint']}")
        choices = {'F': full}
        audit = []
        full_mask = (1 << len(f['grants'])) - 1
        for mask in masks(f):
            grants, candidate = verify_subset(exe, f, mask)
            tokens, _ = replay.render(server, candidate)
            gate = native(exe, 'assess_subset', f['episode'], f['checkpoint'], mask, len(full), len(tokens))
            approved = len(tokens) < len(full)
            require(replay.canonical(gate) == replay.canonical(dict(approved=approved, messages=candidate if approved else f['original'])),
                    'subset native gate mismatch')
            label = 'S' + str(mask)
            if mask == full_mask:
                require(('O' in old['choices']) == approved and (not approved or tokens == old['choices']['O']),
                        'recaptured all-grant candidate mismatch')
            if approved:
                choices[label] = tokens
            audit.append(dict(choice=label, mask=mask, all_grants=mask==full_mask, grants=grants,
                              token_count=len(tokens), lcp_with_full=common_prefix(full,tokens),
                              approved_for_offline_analysis=approved, tokens_sha256=replay.digest(tokens)))
        rows.append(dict(episode=f['episode'], checkpoint=f['checkpoint'], choices=choices,
                         all_grant_choice='S'+str(full_mask) if 'O' in old['choices'] else None, subsets=audit))
    return rows


def prefix_safe(full, candidate, prior, g):
    """Sufficient pointwise reuse dominance for all unknown generated suffixes.

    Conditional on the entire prior prompt remaining resident as in seq.reuse_bounds.
    A shared prefix through full's upper reuse cap covers every possible full reuse.
    Alternatively, candidate's guaranteed reuse alone may dominate that cap.
    """
    upper = seq.reuse_bounds(full, prior, g)[1]
    lower = seq.reuse_bounds(candidate, prior, g)[0]
    return len(candidate)<len(full) and (lower>=upper or
            (len(candidate)-1>=upper and common_prefix(full,candidate)>=upper))


def check_steps(steps, g):
    require(isinstance(steps,list) and 1<=len(steps)<=MAX_STEPS, 'step limit')
    require(integer(g) and g<=replay.N_PREDICT, 'suffix limit')
    for c in steps:
        require(isinstance(c,dict) and 'F' in c and len(c)<=1<<MAX_GRANTS, 'choice limit')
        for k,v in c.items():
            require(k=='F' or k in {'S'+str(i) for i in range(1,1<<MAX_GRANTS)}, 'choice ID')
            require(isinstance(v,list) and 1<=len(v)<=replay.MAX_PROMPT and
                    all(integer(t) and t<=2147483647 for t in v), 'invalid token array')
            require(k=='F' or len(v)<len(c['F']), 'nonreducing choice')


def optimum(steps,g,bound):
    check_steps(steps,g)
    require(type(bound) is int and bound in (0,1),'invalid bound')
    states={None:(0,0,())}
    previous={None:None}
    for choices in steps:
        states={a:min((v[0]+tr.work(p,previous[b],g)[bound],v[1]+(a!='F'),v[2]+(a,))
                      for b,v in states.items()) for a,p in choices.items()}
        previous=choices
    return min(states.values())[2]


def online(steps,g):
    """Prefix-compatible one-step diagnostic; no future checkpoint access."""
    check_steps(steps,g)
    path=[]
    prior=None
    for c in steps:
        eligible=[a for a,p in c.items() if a!='F' and prefix_safe(c['F'],p,prior,g)]
        # Prefer minimum worst-case work, then shortest prompt, then stable ID.
        choice=min(eligible,key=lambda a:(tr.work(c[a],prior,g)[1],len(c[a]),a)) if eligible else 'F'
        path.append(choice)
        prior=c[choice]
    return tuple(path)


def evaluate(rows):
    episodes=[]
    g=replay.N_PREDICT
    for name in replay.EPISODES:
        rr=[r for r in rows if r['episode']==name]
        steps=[r['choices'] for r in rr]
        restricted=[{a:p for a,p in r['choices'].items() if a=='F' or a==r['all_grant_choice']} for r in rr]
        paths={'full':tuple('F' for _ in steps),
               'all_grants_lower':optimum(restricted,g,0),'all_grants_upper':optimum(restricted,g,1),
               'expanded_lower':optimum(steps,g,0),'expanded_upper':optimum(steps,g,1),
               'prefix_safe_online':online(steps,g)}
        policies={}
        for policy,path in paths.items():
            lo,hi=tr.path_cost(steps,path,g)
            policies[policy]=dict(path=list(path),new_tokens_lower=lo,new_tokens_upper=hi,
                                  prompt_tokens=sum(len(c[a]) for c,a in zip(steps,path)),
                                  candidate_requests=sum(a!='F' for a in path))
        require(policies['expanded_lower']['new_tokens_lower']<=policies['all_grants_lower']['new_tokens_lower'] and
                policies['expanded_upper']['new_tokens_upper']<=policies['all_grants_upper']['new_tokens_upper'], 'expanded optimum regression')
        transitions=[]
        prior={'cold':None}
        for r in rr:
            c=r['choices']
            for b,p in prior.items():
                for a,q in c.items():
                    if a=='F':
                        continue
                    transitions.append(dict(checkpoint=r['checkpoint'],previous_choice=b,choice=a,
                                            warm=p is not None,prefix_safe=prefix_safe(c['F'],q,p,g),
                                            full_new_bounds=list(tr.work(c['F'],p,g)),candidate_new_bounds=list(tr.work(q,p,g))))
            prior=c
        episodes.append(dict(episode=name,policies=policies,candidate_transitions=transitions))
    totals={p:{k:sum(e['policies'][p][k] for e in episodes) for k in
              ('new_tokens_lower','new_tokens_upper','prompt_tokens','candidate_requests')} for p in episodes[0]['policies']}
    full=totals['full']
    for p,v in totals.items():
        same=all(e['policies'][p]['path']==e['policies']['full']['path'] for e in episodes)
        v['conditional_delta_interval_vs_full']=[0,0] if same else [v['new_tokens_lower']-full['new_tokens_upper'],v['new_tokens_upper']-full['new_tokens_lower']]
    transitions=[t for e in episodes for t in e['candidate_transitions']]
    subsets=[a for r in rows for a in r['subsets']]
    counts=dict(subsets_evaluated=len(subsets),proper_subsets=sum(not a['all_grants'] for a in subsets),
                admitted_subsets=sum(a['approved_for_offline_analysis'] for a in subsets),
                warm_candidate_transitions=sum(t['warm'] for t in transitions),
                warm_prefix_safe_transitions=sum(t['warm'] and t['prefix_safe'] for t in transitions),
                warm_from_full_prefix_safe_transitions=sum(t['warm'] and t['previous_choice']=='F' and t['prefix_safe'] for t in transitions))
    return dict(episodes=episodes,policies=totals,counts=counts)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('manifest','historical-report','catalog','output','exe','historical-exe','shadow-exe','model-file','engine-bin'):
        p.add_argument('--'+k,type=Path,required=True)
    p.add_argument('--template-date',required=True,help='Historical template date, DD Mon YYYY (English)')
    p.add_argument('--port',type=int,default=8087)
    p.add_argument('--timeout',type=int,default=30)
    a=p.parse_args()
    require(not a.output.exists() and 1<=a.port<=65535 and 1<=a.timeout<=600,'output or arguments invalid')
    template_date=validate_template_date(a.template_date)
    m,report,catalog=map(tr.read,(a.manifest,a.historical_report,a.catalog))
    previous=tr.analyze(m,catalog,report)
    exe,old,shadow,model,engine=(x.resolve(strict=True) for x in (a.exe,a.historical_exe,a.shadow_exe,a.model_file,a.engine_bin))
    s=m['settings']
    args=SimpleNamespace(source_tree=tr.BASE_TREE,engine_revision=tr.ENGINE,server_config=s['server_config_operator'],
                         port=s['port'],timeout=s['timeout'],repeats=s['repeats'])
    require(a.port==s['port'] and replay.canonical(seq.register(args,old,shadow,model,engine))==replay.canonical(m),
            'historical registration mismatch')
    server=Server(a.port,a.timeout)
    before=seq.preflight(server,model)
    require(replay.canonical(before)==replay.canonical(catalog.get('observed_server')), 'server/catalog property mismatch')
    rows=capture(DatePinnedServer(server,template_date),exe,m,catalog['rows'])
    require(seq.preflight(server,model)==before,'server properties changed')
    result=evaluate(rows)
    require(result['policies']['all_grants_lower']['new_tokens_lower']==previous['policies']['oracle_lower']['new_tokens_lower'] and
            result['policies']['all_grants_upper']['new_tokens_upper']==previous['policies']['oracle_upper']['new_tokens_upper'], 'original oracle reconciliation failed')
    result.update(schema='sco-prefix-feasibility-v2',template_rendering=dict(chat_template_kwargs={'date_string':template_date},historical_token_identity_verified=True),scope='authored grants only; conditional offline analysis, no new semantic authority',
                  manifest_sha256=replay.digest(m),historical_report_sha256=replay.digest(report),old_catalog_sha256=replay.digest(catalog),
                  evaluator_sha256=sha(Path(__file__)),subset_binary_sha256=sha(exe),rows_sha256=replay.digest(rows),rows=rows,
                  generation_suffix_budget=replay.N_PREDICT,completion_requests=0,actual_cache_authority=False,live_cache_aware_qualified=False,
                  historical_quality_gate_pass=report['quality_gate_pass'])
    require(len(replay.canonical(result))<=MAX_RESPONSE//2,'result byte budget exceeded')
    replay.write_new(a.output,result)
    print('Prefix feasibility:',a.output,'completion requests: 0')
    print(json.dumps(dict(counts=result['counts'],policies=result['policies']),indent=2))
    return 0


if __name__=='__main__':
    sys.exit(main())
