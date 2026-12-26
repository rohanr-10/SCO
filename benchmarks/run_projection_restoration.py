"""D6b-a: offline restoration stress and coupled suffix audit, no engine calls."""
import argparse
import json
from pathlib import Path
import subprocess
import sys

import run_projection_trajectory as tr
import run_projection_adapter as adapter
import run_replay as replay
from run_trajectory import read
from run_llama import require, native, sha, integer
from run_cache import common_prefix

BASE_TREE = '84af806e86162cdb25d3866f3eeb8d2c3aea5c7b'
RUNNERS = ('run_projection_trajectory.py','run_projection_adapter.py','run_llama.py',
           'run_replay.py','run_cache.py','run_prefix.py','run_sequential.py',
           'run_comparative.py','run_trajectory.py')


def same(a,b):
    return replay.canonical(a)==replay.canonical(b)


class RecordedTransport:
    """Replay exact stored template/token responses. No network or cache claim."""
    def __init__(self, report):
        self.prompts, self.tokens = {}, {}
        require(type(report['rows']) is list and len(report['rows'])==len(tr.CASES)*tr.STEPS,
                'registered row count')
        for row in report['rows']:
            manifests={'full':row['fixture']['full'],'simple_dedup':row['dedup']['candidate'],
                       'original':row['fixture']['original'],'candidate':row['fixture']['candidate']}
            require(set(row['renders'])==set(manifests),'render keys')
            for name, messages in manifests.items():
                require(type(messages) is list and 0<len(messages)<=3*tr.STEPS,'message budget')
                wire=[dict(role=m['role'],content=m['content']) for m in messages]
                r=row['renders'][name]
                require(set(r)=={'prompt','tokens'} and type(r['prompt']) is str and
                        len(r['prompt'])<=8192 and type(r['tokens']) is list and
                        0<len(r['tokens'])<=replay.MAX_PROMPT and
                        all(integer(t) and t<=2147483647 for t in r['tokens']),'recorded render limits')
                key=replay.canonical(wire)
                require(self.prompts.setdefault(key,r['prompt'])==r['prompt'],'recorded template drift')
                require(self.tokens.setdefault(r['prompt'],r['tokens'])==r['tokens'],'recorded token drift')

    def call(self,path,payload):
        if path=='/apply-template':
            require(set(payload)=={'messages','chat_template_kwargs'} and
                    payload['chat_template_kwargs']=={'date_string':adapter.DATE},'template request drift')
            key=replay.canonical(payload['messages'])
            require(key in self.prompts,'missing recorded manifest')
            return {'prompt':self.prompts[key]}
        require(path=='/tokenize' and set(payload)=={'content','add_special','parse_special','with_pieces'} and
                payload['add_special'] is False and payload['parse_special'] is True and
                payload['with_pieces'] is False,'unsupported recorded request')
        require(payload['content'] in self.tokens,'missing recorded token array')
        return {'tokens':self.tokens[payload['content']][:]}


def validate(report,exe):
    require(report.get('schema')=='sco-projection-trajectory-shadow-v1' and
            report.get('completion_requests')==0 and report.get('actual_cache_authority') is False and
            report.get('live_cache_aware_qualified') is False,'historical report scope')
    require(report['configuration']['template_date']==adapter.DATE,'historical date')
    rebuilt=tr.capture(RecordedTransport(report),exe,report['configuration'])
    require(same(rebuilt,report),'historical replay mismatch')


def coupled_delta(original,candidate,prior,g):
    """Exact range over a shared prior and every suffix of length <=g.

    For either prompt, an arbitrary suffix is equivalent for LCP work to its
    longest matching prefix with either continuation (or the empty suffix).
    Enumerate those prefixes, not arbitrary vocabulary sequences.
    """
    require(integer(g) and g<=tr.G and all(type(x) is list and 0<len(x)<=replay.MAX_PROMPT
            and all(integer(t) and t<=2147483647 for t in x) for x in (original,candidate,prior)),
            'invalid coupled inputs')
    suffixes={()}
    for p in (original,candidate):
        if p[:len(prior)]==prior:
            continuation=p[len(prior):len(prior)+g]
            suffixes.update(tuple(continuation[:i]) for i in range(1,len(continuation)+1))
    deltas=[]
    for suffix in suffixes:
        resident=prior+list(suffix)
        def new(p): return len(p)-min(common_prefix(p,resident),len(p)-1)
        deltas.append(new(candidate)-new(original))
    return [min(deltas),max(deltas)]


def tokens(row,arm):
    return row['renders'][row['selected'] if arm=='gated' else arm]['tokens']


def metrics(sequence):
    result=dict(prompt_tokens=0,prior_only_new=0,new_tokens_lower=0,new_tokens_upper=0)
    prior=[]
    for p in sequence:
        for k,v in tr.work(p,prior).items(): result[k]+=v
        prior=p
    return result


def compare(a,b):
    return dict(prior_only_delta=a['prior_only_new']-b['prior_only_new'],
                conditional_delta=[a['new_tokens_lower']-b['new_tokens_upper'],
                                   a['new_tokens_upper']-b['new_tokens_lower']])


def analyze(report,exe):
    # Caller must validate the complete D6a report first.
    scenarios=[]; local=[]
    for case in tr.CASES:
        rows=[r for r in report['rows'] if r['case']==case]
        require(len(rows)==tr.STEPS,'case row count')
        full=[tokens(r,'full') for r in rows]
        gated=[tokens(r,'gated') for r in rows]
        for i,r in enumerate(rows):
            if r['gate']['conditional_candidate']:
                require(i>0,'unexpected cold candidate')
                bounds=coupled_delta(r['renders']['original']['tokens'],r['renders']['candidate']['tokens'],gated[i-1],tr.G)
                local.append(dict(case=case,checkpoint=i,delta=bounds,strict_savings=bounds[1]<0))
            if not i: continue
            missing=len(rows[i-1]['fixture']['full'])-len(r['fixture']['prior'])
            require(missing>=0,'prior manifest count')
            if not missing: continue
            expected=dict(restored=r['fixture']['full'],restored_prior_omissions=missing,
                          projection_enabled=False,future_retain_all=True)
            require(same(native(exe,'restore',case,report['binding'],r['path']),expected),'native restoration mismatch')
            restored=gated[:i]+full[i:]
            # Diagnostic late switch only, NOT the old historical compiler.
            delayed=full[:i]+gated[i:]
            fm,gm,rm,dm=map(metrics,(full,gated,restored,delayed))
            scenarios.append(dict(case=case,restore_at=i,restored_prior_omissions=missing,
                recovery=expected,full=fm,gated=gm,restore=rm,late_switch=dm,
                restore_vs_full=compare(rm,fm),restore_vs_gated=compare(rm,gm),
                late_switch_vs_gated=compare(dm,gm),
                restore_step=tr.work(full[i],gated[i-1]),
                full_step=tr.work(full[i],full[i-1])))
    return dict(schema='sco-projection-restoration-shadow-v1',historical_digest=replay.digest(report),
                completion_requests=0,actual_cache_authority=False,live_cache_aware_qualified=False,
                summary=dict(restoration_scenarios=len(scenarios),local_candidates=len(local),
                             local_strict_savings_all_suffixes=sum(r['strict_savings'] for r in local),
                             restore_prior_only_cheaper_than_full=sum(r['restore_vs_full']['prior_only_delta']<0 for r in scenarios),
                             restore_prior_only_costlier_than_full=sum(r['restore_vs_full']['prior_only_delta']>0 for r in scenarios)),
                local=local,scenarios=scenarios)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('historical','historical-exe','exe','output'): p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args()
    require(not a.output.exists(),'output exists')
    report=read(a.historical); c=report['configuration']; old=a.historical_exe.resolve(strict=True); exe=a.exe.resolve(strict=True)
    require(c['source_tree_operator']==BASE_TREE and c['engine_revision_operator']==adapter.ENGINE and
            c['model_sha256']==adapter.MODEL_SHA and c['registry']=='d6a-six-authored-four-step-v1' and
            c['generated_suffix_bound']==tr.G and c['tokenization']==dict(add_special=False,parse_special=True,with_pieces=False),
            'historical registration mismatch')
    require(c['exe_sha256']==sha(old) and set(c['runner_files'])==set(RUNNERS) and
            all(c['runner_files'][n]==sha(Path(__file__).with_name(n)) for n in RUNNERS),'historical executable or runner mismatch')
    digest=sha(exe)
    validate(report,old)
    result=analyze(report,exe)
    require(sha(exe)==digest and sha(old)==c['exe_sha256'] and
            all(c['runner_files'][n]==sha(Path(__file__).with_name(n)) for n in RUNNERS),'execution identity drift')
    result['restoration_exe_sha256']=digest
    result['audit_runner_sha256']=sha(Path(__file__))
    replay.write_new(a.output,result)
    print(json.dumps(dict(summary=result['summary'],local=result['local'],scenarios=[
        {k:r[k] for k in ('case','restore_at','restored_prior_omissions','restore_vs_full','restore_vs_gated','late_switch_vs_gated')}
        for r in result['scenarios']]),indent=2))
    print('Offline restoration:',a.output,'completion requests: 0; live authority: false')


if __name__=='__main__':
    try: main()
    except (RuntimeError,OSError,ValueError,KeyError,TypeError,subprocess.SubprocessError) as exc:
        print(f'Restoration rejected: {exc}',file=sys.stderr); sys.exit(1)
