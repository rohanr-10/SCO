"""D6a authored multi-turn shadow trajectories; no completion or live authority."""
import argparse
import json
from pathlib import Path
import subprocess
import sys

import run_projection_adapter as adapter
import run_replay as replay
import run_sequential as sequential
from run_prefix import prefix_safe
from run_llama import Server, native, require, integer, sha, MAX_RESPONSE

CASES = ('repeat', 'mixed', 'versions', 'unique', 'long', 'protected')
QUESTIONS = ('Which database is configured for Atlas?', 'Which region is configured for Atlas?',
             'Which release channel is configured for Atlas?', 'What is the Atlas database?')
ANSWERS = ('SQLite', 'west', 'stable')
STEPS = 4
G = replay.N_PREDICT
ARMS = ('full', 'simple_dedup', 'gated')


def batch(case, step):
    require(case in CASES and type(step) is int and 0 <= step < STEPS, 'unknown fixture')
    text = ' '.join([adapter.SNAPSHOT]*4) if case == 'long' else adapter.SNAPSHOT
    role, first = ('system', adapter.SYSTEM) if not step else ('assistant', ANSWERS[step-1])
    messages = [dict(id=3*step+i, role=r, content=t) for i,(r,t) in enumerate(
        [(role,first),('user',text),('user',QUESTIONS[step])],1)]
    allowed = case != 'protected' and not (case == 'mixed' and step in (1,3))
    version = step+1 if case == 'unique' else 2 if case in ('mixed','versions') and step >= 2 else 1
    # All other identity components are constant within this authored episode.
    # No text-based classification: this registry is the host authorization.
    return messages, (version,text) if allowed else None


def reference(case, path):
    require(type(path) is str and 1 <= len(path) <= STEPS and path[0]=='x' and
            all(c in 'rp' for c in path[1:]), 'invalid decision path')
    full, visible, edges, seen = [], [], [], {}
    for step in range(len(path)):
        messages,key = batch(case,step)
        full.extend(messages)
        witness = seen.get(key) if key is not None else None
        candidate = [m for m in messages if witness is None or m['id']!=messages[1]['id']]
        new_edges = [[messages[1]['id'],witness]] if witness is not None else []
        if step == len(path)-1:
            return dict(case=case,prior=visible,full=full,original=visible+messages,
                        candidate=visible+candidate,witnesses=edges+new_edges)
        selected = path[step+1]=='p'
        visible.extend(candidate if selected else messages)
        if selected:
            edges.extend(new_edges)
        if key is not None and witness is None:
            seen[key]=messages[1]['id']
    raise AssertionError('unreachable')


class TrajectoryAdapter(adapter.Adapter):
    def render_once(self, messages):
        require(0 < len(messages) <= 3*STEPS and messages[0]['role']=='system' and
                messages[-1]['role']=='user','fixture roles')
        wire=[]
        for i,m in enumerate(messages):
            require(set(m)=={'id','role','content'} and type(m['id']) is int and
                    m['role'] in (('system',) if i==0 else ('user','assistant')) and
                    type(m['content']) is str and 0<len(m['content'])<=512 and
                    all(32<=ord(c)<=126 for c in m['content']) and '<|' not in m['content'] and
                    m['content']==m['content'].strip(),'unsupported fixture field')
            wire.append(dict(role=m['role'],content=m['content']))
        date_prefix='Cutting Knowledge Date: December 2023\nToday Date: '+self.date+'\n\n'
        expected=''.join(adapter.header(m['role'])+(date_prefix if i==0 else '')+m['content']+adapter.EOT
                         for i,m in enumerate(wire))+adapter.header('assistant')
        prompt=self.server.call('/apply-template',dict(messages=wire,chat_template_kwargs={'date_string':self.date})).get('prompt')
        require(type(prompt) is str and prompt in (expected,adapter.BOS+expected),'trajectory exact template mismatch')
        bos=prompt.startswith(adapter.BOS)
        require(self.bos is None or self.bos==bos,'template BOS drift')
        self.bos=bos
        tokens=self.server.call('/tokenize',dict(content=prompt,add_special=False,parse_special=True,with_pieces=False)).get('tokens')
        require(type(tokens) is list and 0<len(tokens)<=replay.MAX_PROMPT and
                all(integer(t) and t<=2147483647 for t in tokens),'invalid token array')
        return dict(prompt=prompt,tokens=tokens)


def assess(exe,case,binding,path,arrays):
    require(len(arrays)==3 and all(len(a)<=replay.MAX_PROMPT and
            all(integer(t) and t<=2147483647 for t in a) for a in arrays) and arrays[0] and arrays[1] and
            bool(arrays[2])==(len(path)>1),'invalid native input')
    payload=' '.join(str(x) for a in arrays for x in [len(a),*a]).encode('ascii')
    p=subprocess.run([str(exe),'assess',case,binding,path],input=payload,capture_output=True,timeout=15,check=True)
    require(len(p.stdout)<=MAX_RESPONSE,'native output budget')
    return json.loads(p.stdout)


def expected_gate(fixture,step,original,candidate,prior):
    new=[e for e in fixture['witnesses'] if e[0]>3*step]
    return adapter.expected_gate({'witnesses':new},original,candidate,prior)


def work(tokens,prior):
    lo,hi=sequential.reuse_bounds(tokens,prior or None,G)
    return dict(prompt_tokens=len(tokens),prior_only_new=len(tokens)-lo,
                new_tokens_lower=len(tokens)-hi,new_tokens_upper=len(tokens)-lo)


def capture(server,exe,configuration):
    renderer=TrajectoryAdapter(server,configuration['template_date'])
    binding=replay.digest(configuration)
    totals={a:dict(prompt_tokens=0,prior_only_new=0,new_tokens_lower=0,new_tokens_upper=0,
                   omitted_deliveries=0) for a in ARMS}
    rows=[]
    for case in CASES:
        path='x'
        previous={a:[] for a in ARMS}
        previous_messages=[]
        for step in range(STEPS):
            fixture=reference(case,path)
            require(replay.canonical(native(exe,'emit',case,binding,path))==replay.canonical({'fixture':fixture}),
                    'native trajectory fixture mismatch')
            require(fixture['prior']==previous_messages,'committed manifest drift')
            # Independent exact authorized dedup baseline always takes the structural candidate.
            dedup=reference(case,'x'+'p'*step)
            manifests={'full':fixture['full'],'simple_dedup':dedup['candidate'],
                       'original':fixture['original'],'candidate':fixture['candidate']}
            renders={k:renderer.render(v) for k,v in manifests.items()}
            if step:
                require(renderer.render(fixture['prior'])['tokens']==previous['gated'],'prior token identity drift')
            for a in manifests:
                for b in manifests:
                    if manifests[a]==manifests[b]:
                        require(renders[a]==renders[b],'identical manifest rendering drift')
            original,candidate=(renders[k]['tokens'] for k in ('original','candidate'))
            prior=previous['gated']
            gate=expected_gate(fixture,step,original,candidate,prior)
            observed=assess(exe,case,binding,path,[original,candidate,prior])
            require(replay.canonical(observed)==replay.canonical({'fixture':fixture,'gate':gate}),'native trajectory gate mismatch')
            selected='candidate' if gate['conditional_candidate'] else 'original'
            chosen=manifests[selected]
            previous_messages=chosen
            selected_renders={a:renders[a] for a in ('full','simple_dedup')}
            selected_renders['gated']=renders[selected]
            metrics={a:work(selected_renders[a]['tokens'],previous[a]) for a in ARMS}
            for a in ARMS:
                for key,value in metrics[a].items(): totals[a][key]+=value
                previous[a]=selected_renders[a]['tokens']
            totals['gated']['omitted_deliveries']+=gate['new_omissions']
            totals['simple_dedup']['omitted_deliveries']+=sum(e[0]>3*step for e in dedup['witnesses'])
            rows.append(dict(case=case,checkpoint=step,path=path,fixture=fixture,dedup=dedup,
                             renders=renders,selected=selected,gate=gate,metrics=metrics,
                             suffix_safe=bool(step and gate['conditional_candidate'] and prefix_safe(original,candidate,prior,G))))
            path+='p' if selected=='candidate' else 'r'
    full=totals['full']
    for t in totals.values():
        t['conditional_delta_interval_vs_full']=[t['new_tokens_lower']-full['new_tokens_upper'],
                                               t['new_tokens_upper']-full['new_tokens_lower']]
        t['prior_only_delta_vs_full']=t['prior_only_new']-full['prior_only_new']
    totals['full']['conditional_delta_interval_vs_full']=[0,0]
    return dict(schema='sco-projection-trajectory-shadow-v1',configuration=configuration,binding=binding,
                bos_present=renderer.bos,rows=rows,totals=totals,completion_requests=0,
                actual_cache_authority=False,live_cache_aware_qualified=False,
                summary=dict(episodes=len(CASES),checkpoints=len(rows),
                             selected=sum(r['gate']['conditional_candidate'] for r in rows),
                             suffix_safe_selected=sum(r['suffix_safe'] for r in rows),
                             no_new_omission=sum(r['gate']['no_new_omission'] for r in rows)))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','model-file','engine-bin','output'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--source-tree',required=True)
    p.add_argument('--engine-revision',required=True)
    p.add_argument('--port',type=int,default=8087)
    p.add_argument('--timeout',type=int,default=30)
    a=p.parse_args()
    require(1<=a.port<=65535 and 1<=a.timeout<=300,'invalid transport limits')
    require(len(a.source_tree)==40 and all(c in '0123456789abcdef' for c in a.source_tree) and
            a.engine_revision==adapter.ENGINE,'source registration')
    require(not a.output.exists(),'output exists')
    exe,model,engine=(x.resolve(strict=True) for x in (a.exe,a.model_file,a.engine_bin))
    require(sha(model)==adapter.MODEL_SHA,'unregistered model bytes')
    server=Server(a.port,a.timeout)
    observed=sequential.preflight(server,model)
    files=[Path(__file__).with_name(name) for name in ('run_projection_trajectory.py','run_projection_adapter.py',
           'run_llama.py','run_replay.py','run_cache.py','run_prefix.py','run_sequential.py','run_comparative.py','run_trajectory.py')]
    configuration=dict(source_tree_operator=a.source_tree,engine_revision_operator=a.engine_revision,
        exe_sha256=sha(exe),engine_sha256=sha(engine),model_sha256=adapter.MODEL_SHA,
        runner_files={f.name:sha(f) for f in files},observed_server=observed,template_date=adapter.DATE,
        tokenization=dict(add_special=False,parse_special=True,with_pieces=False),
        registry='d6a-six-authored-four-step-v1',generated_suffix_bound=G,
        cache_assumption='hypothetical prior prompt prefix, zero or up to registered suffix bound; no live evidence')
    result=capture(server,exe,configuration)
    require(sequential.preflight(server,model)==observed and sha(exe)==configuration['exe_sha256'] and
            sha(engine)==configuration['engine_sha256'] and all(sha(f)==configuration['runner_files'][f.name] for f in files),
            'configuration drift')
    replay.write_new(a.output,result)
    print(json.dumps(dict(summary=result['summary'],totals=result['totals']),indent=2))
    print('Shadow trajectory:',a.output,'completion requests: 0; live authority: false')


if __name__=='__main__':
    try:
        main()
    except (RuntimeError,OSError,ValueError,subprocess.SubprocessError) as exc:
        print(f'Trajectory rejected: {exc}',file=sys.stderr)
        sys.exit(1)
