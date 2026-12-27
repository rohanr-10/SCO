"""D6b-b1 expanded registered development workload; shadow tokens, no dispatch."""
import argparse
import json
from pathlib import Path
import subprocess
import sys

import run_projection_adapter as adapter
import run_projection_trajectory as tr
import run_projection_restoration as audit
import run_replay as replay
import run_sequential as seq
from run_llama import Server, require, integer, sha, MAX_RESPONSE

STEPS = 6
CASES = ('stable', 'evolution', 'scope', 'authority', 'envelope', 'history', 'unique', 'long', 'instructions')
SYSTEM = adapter.SYSTEM
REGISTRY_SHA = '5e0b2606514f0f2ca5faf0c786ac50b28aaee450289bc99266c52b0ffd428509'
V1 = 'Application snapshot: Atlas database is SQLite. Atlas region is west. Atlas release channel is stable.'
V2 = 'Application snapshot: Atlas database is PostgreSQL. Atlas region is east. Atlas release channel is beta.'
LONG = V1 + ' Atlas backup schedule is daily. Atlas owner is operations. Atlas retention is thirty days. Atlas audit mode is enabled. Atlas build system is Ninja. Atlas deployment tier is staging. Atlas editor theme is dark. Atlas service port is 8080. Atlas language is C++.'
Q = ('Which database is configured for Atlas?', 'Which region is configured for Atlas?',
     'Which release channel is configured for Atlas?', 'What is the Atlas database?',
     'Which region is configured for Atlas?', 'Which release channel is configured for Atlas?')
A = ('SQLite', 'west', 'stable', 'SQLite', 'west', 'stable')


def registry():
    """Host-assigned types/identity/authorization, never inferred from text."""
    result = {}
    for case in CASES:
        rows = []
        for i in range(STEPS):
            mode, scope, version, auth, text, question, answer = 'A', 'atlas', 'v1', 'grant1', V1, Q[i], A[i]
            if case == 'evolution':
                if i >= 2:
                    version, text = 'v2', V2
                    question, answer = (('What was the Atlas region in the first snapshot?', 'west'),
                                        ('What is the latest Atlas database?', 'PostgreSQL'),
                                        ('What was the Atlas database in the first snapshot?', 'SQLite'),
                                        ('What is the latest Atlas release channel?', 'beta'))[i-2]
            elif case == 'scope':
                scope = 'atlas-sandbox' if i in (1, 2, 5) else 'atlas-production'
            elif case == 'authority':
                # Independent grants, not revocation. Historical grants stay valid.
                mode = 'U' if i in (1, 4) else 'A'
                auth = 'grant2' if i >= 2 else 'grant1'
            elif case == 'envelope':
                mode = 'E' if i in (1, 3, 5) else 'A'
            elif case == 'history':
                # Repeated occurrence is itself task relevant, never projectable.
                mode, text = 'P', 'Event record: Atlas backup completed.'
                question, answer = 'How many Atlas backup event records have appeared so far?', str(i+1)
            elif case == 'unique':
                version = 'v'+str(i+1)
            elif case == 'long':
                text = LONG
                question, answer = (('Which database is configured for Atlas?', 'SQLite'),
                                    ('Who owns Atlas?', 'operations'),
                                    ('Which build system is configured for Atlas?', 'Ninja'),
                                    ('What is the Atlas service port?', '8080'),
                                    ('What is the Atlas deployment tier?', 'staging'),
                                    ('What is the Atlas backup schedule?', 'daily'))[i]
            elif case == 'instructions':
                mode, text = 'P', ('My preferred editor theme is dark. Please use this preference.' if i < 3 else
                                   'My preferred editor theme is now light. Please use this preference.')
                question, answer = (('What was my first preferred editor theme?', 'dark') if i == 4 else
                                    ('What is my current preferred editor theme?', 'dark' if i < 3 else 'light'))
            rows.append([mode, scope, version, auth, text, question, answer])
        result[case] = rows
    return result


def reference(rows, path):
    require(type(path) is str and 1 <= len(path) <= STEPS and path[0] == 'x' and
            all(x in 'rp' for x in path[1:]) and len(rows) >= len(path), 'invalid path')
    full, visible, edges, seen, identities = [], [], [], {}, {}
    for i, row in enumerate(rows[:len(path)]):
        mode, scope, version, auth, text, question, _ = row
        role, first = ('system', SYSTEM) if not i else ('assistant', rows[i-1][6])
        messages = [dict(id=3*i+j, role=r, content=t) for j,(r,t) in enumerate(
            [(role,first),('user',text),('user',question)],1)]
        full.extend(messages)
        if mode != 'P':
            identity = (scope,version)
            require(identities.setdefault(identity,text) == text, 'snapshot identity collision')
        key = (scope,version,auth,text) if mode == 'A' else None
        witness = seen.get(key) if key is not None else None
        candidate = [m for m in messages if witness is None or m['id'] != messages[1]['id']]
        new_edges = [[messages[1]['id'],witness]] if witness is not None else []
        if i == len(path)-1:
            return dict(prior=visible,full=full,original=visible+messages,candidate=visible+candidate,witnesses=edges+new_edges)
        project = path[i+1] == 'p'
        visible.extend(candidate if project else messages)
        if project: edges.extend(new_edges)
        if key is not None and witness is None: seen[key] = messages[1]['id']
    raise AssertionError('unreachable')


def native(exe, rows, path, binding, arrays=None):
    payload = '\n'.join('\t'.join(r) for r in rows[:len(path)])+'\n'
    if arrays is not None:
        require(len(arrays)==3 and all(type(a) is list and len(a)<=replay.MAX_PROMPT and
                all(integer(t) and t<=2147483647 for t in a) for a in arrays) and arrays[0] and arrays[1] and
                bool(arrays[2])==(len(path)>1),'token input')
        payload += ' '.join(str(x) for a in arrays for x in [len(a),*a])
    p = subprocess.run([str(exe),'emit' if arrays is None else 'assess',binding,path],
                       input=payload.encode('ascii'),capture_output=True,timeout=15,check=True)
    require(len(p.stdout)<=MAX_RESPONSE,'native output budget')
    return json.loads(p.stdout)


class Renderer(adapter.Adapter):
    def render_once(self,messages):
        require(0<len(messages)<=3*STEPS and messages[0]['role']=='system' and messages[-1]['role']=='user','fixture roles')
        wire=[]
        for i,m in enumerate(messages):
            require(set(m)=={'id','role','content'} and type(m['id']) is int and
                    m['role'] in (('system',) if i==0 else ('user','assistant')) and
                    type(m['content']) is str and 0<len(m['content'])<=512 and
                    all(32<=ord(c)<=126 for c in m['content']) and '<|' not in m['content'] and
                    m['content']==m['content'].strip(),'unsupported field')
            wire.append(dict(role=m['role'],content=m['content']))
        date_prefix='Cutting Knowledge Date: December 2023\nToday Date: '+self.date+'\n\n'
        expected=''.join(adapter.header(m['role'])+(date_prefix if i==0 else '')+m['content']+adapter.EOT
                         for i,m in enumerate(wire))+adapter.header('assistant')
        prompt=self.server.call('/apply-template',dict(messages=wire,chat_template_kwargs={'date_string':self.date})).get('prompt')
        require(type(prompt) is str and prompt in (expected,adapter.BOS+expected),'expanded template mismatch')
        bos=prompt.startswith(adapter.BOS)
        require(self.bos is None or self.bos==bos,'BOS drift'); self.bos=bos
        tokens=self.server.call('/tokenize',dict(content=prompt,add_special=False,parse_special=True,with_pieces=False)).get('tokens')
        require(type(tokens) is list and 0<len(tokens)<=replay.MAX_PROMPT and
                all(integer(t) and t<=2147483647 for t in tokens),'invalid token array')
        return dict(prompt=prompt,tokens=tokens)


def capture(server,exe,config):
    renderer=Renderer(server,config['template_date']); binding=replay.digest(config)
    data=registry(); rows=[]
    require(replay.digest(data)==REGISTRY_SHA,'registered workload drift')
    arms=('full','simple_dedup','gated')
    totals={a:dict(prompt_tokens=0,prior_only_new=0,new_tokens_lower=0,new_tokens_upper=0,omitted_deliveries=0) for a in arms}
    for case,episode in data.items():
        path='x'; previous={a:[] for a in arms}; visible=[]
        for step in range(STEPS):
            fixture=reference(episode,path)
            require(native(exe,episode,path,binding)=={'fixture':fixture},'native manifest mismatch')
            require(fixture['prior']==visible,'committed manifest drift')
            dedup=reference(episode,'x'+'p'*step)
            manifests=dict(full=fixture['full'],simple_dedup=dedup['candidate'],original=fixture['original'],candidate=fixture['candidate'])
            renders={k:renderer.render(v) for k,v in manifests.items()}
            if step: require(renderer.render(visible)['tokens']==previous['gated'],'prior token drift')
            for a in manifests:
                for b in manifests:
                    if manifests[a]==manifests[b]: require(renders[a]==renders[b],'identical manifest drift')
            original,candidate=(renders[k]['tokens'] for k in ('original','candidate'))
            prior=previous['gated']; gate=tr.expected_gate(fixture,step,original,candidate,prior)
            require(native(exe,episode,path,binding,[original,candidate,prior])==dict(fixture=fixture,gate=gate),'native gate mismatch')
            selected='candidate' if gate['conditional_candidate'] else 'original'; visible=manifests[selected]
            current=dict(full=renders['full']['tokens'],simple_dedup=renders['simple_dedup']['tokens'],gated=renders[selected]['tokens'])
            metrics={a:tr.work(current[a],previous[a]) for a in arms}
            for a in arms:
                for k,v in metrics[a].items(): totals[a][k]+=v
            totals['gated']['omitted_deliveries']+=gate['new_omissions']
            totals['simple_dedup']['omitted_deliveries']+=sum(e[0]>3*step for e in dedup['witnesses'])
            local_delta=audit.coupled_delta(original,candidate,prior,tr.G) if step and not gate['no_new_omission'] else None
            rows.append(dict(case=case,checkpoint=step,path=path,fixture=fixture,dedup=dedup,renders=renders,
                             selected=selected,gate=gate,metrics=metrics,local_delta=local_delta,
                             expected=episode[step][6],dedup_equals_gated=manifests['simple_dedup']==visible))
            previous=current; path+='p' if selected=='candidate' else 'r'
    episode_totals={}
    for case in data:
        group=[r for r in rows if r['case']==case]
        episode_totals[case]={a:{k:sum(r['metrics'][a][k] for r in group) for k in group[0]['metrics'][a]} for a in arms}
    summary=dict(episodes=len(data),checkpoints=len(rows),selected=sum(r['gate']['conditional_candidate'] for r in rows),
                 no_new_omission=sum(r['gate']['no_new_omission'] for r in rows),
                 different_dedup_gated=sum(not r['dedup_equals_gated'] for r in rows),
                 strict_suffix_savings_selected=sum(r['gate']['conditional_candidate'] and r['local_delta'][1]<0 for r in rows))
    return dict(schema='sco-projection-expanded-shadow-v1',configuration=config,binding=binding,registry=data,
                registry_digest=replay.digest(data),bos_present=renderer.bos,rows=rows,totals=totals,episode_totals=episode_totals,summary=summary,
                completion_requests=0,actual_cache_authority=False,live_cache_aware_qualified=False)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','model-file','engine-bin','output'): p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--source-tree',required=True); p.add_argument('--engine-revision',required=True)
    p.add_argument('--port',type=int,default=8087); p.add_argument('--timeout',type=int,default=300)
    a=p.parse_args()
    require(1<=a.port<=65535 and 1<=a.timeout<=300 and len(a.source_tree)==40 and
            all(c in '0123456789abcdef' for c in a.source_tree) and a.engine_revision==adapter.ENGINE and
            not a.output.exists(),'registration')
    exe,model,engine=(x.resolve(strict=True) for x in (a.exe,a.model_file,a.engine_bin))
    require(sha(model)==adapter.MODEL_SHA,'unregistered model bytes')
    server=Server(a.port,a.timeout); observed=seq.preflight(server,model)
    files=[Path(__file__).with_name(n) for n in (*audit.RUNNERS,'run_projection_restoration.py','run_projection_expanded.py')]
    def identities():
        return dict(exe_sha256=sha(exe),engine_sha256=sha(engine),runner_files={f.name:sha(f) for f in files})
    ids=identities()
    config=dict(**ids,source_tree_operator=a.source_tree,engine_revision_operator=a.engine_revision,
                model_sha256=adapter.MODEL_SHA,observed_server=observed,template_date=adapter.DATE,
                registry_digest=replay.digest(registry()),generated_suffix_bound=tr.G,
                tokenization=dict(add_special=False,parse_special=True,with_pieces=False),
                cache_assumption='hypothetical prior submitted prompt; shared suffix bounds; no live evidence')
    result=capture(server,exe,config)
    require(seq.preflight(server,model)==observed and identities()==ids and sha(model)==adapter.MODEL_SHA,'configuration drift')
    replay.write_new(a.output,result)
    print(json.dumps(dict(summary=result['summary'],totals=result['totals']),indent=2))
    print('Shadow capture:',a.output,'completion requests: 0; live authority: false')


if __name__=='__main__':
    try: main()
    except (RuntimeError,OSError,ValueError,KeyError,TypeError,subprocess.SubprocessError) as exc:
        print(f'Expanded capture rejected: {exc}',file=sys.stderr); sys.exit(1)
