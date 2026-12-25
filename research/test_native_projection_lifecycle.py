"""Differential local retain-all lifecycle traces; no renderer/cache authority."""
import argparse
import random
import subprocess
from pathlib import Path

import projection_lifecycle as ref

PHASES = ('ready', 'reserved', 'sending', 'uncertain', 'blocked')
OPS = ('admit', 'prepare', 'reserve', 'cancel', 'begin', 'uncertain',
       'accepted', 'not_sent', 'invalidate', 'recover')


def reference(ops):
    s = ref.State('life')
    p = None
    rows = []
    for op in ops:
        ok = True
        try:
            if op == 'reset':
                s, p = ref.State('life'), None
            elif op == 'admit':
                s = ref.admit(s)
            elif op == 'prepare':
                p = ref.prepare(s, 'full', b'binding')
            elif op == 'reserve':
                s = ref.reserve(s, p)
            elif op in ('cancel', 'begin', 'uncertain'):
                s = getattr(ref, op)(s, p)
            elif op in ('accepted', 'not_sent'):
                s = ref.finish(s, ref.Receipt(p, op, b'evidence'))
            elif op == 'invalidate':
                s = ref.invalidate(s)
            elif op == 'recover':
                s = ref.recover(s, ref.Rebuild(s.session, s.h, s.f, s.v, s.attempt, True, True))
            else:
                raise AssertionError(op)
        except ref.Rejected:
            ok = False
        rows.append((int(ok), PHASES.index(s.phase), s.h, s.f, s.v, s.attempt, s.h, s.f))
    return rows


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--exe', type=Path, required=True)
    args = parser.parse_args()
    rng = random.Random(9001)
    ops = []
    # Explicit accepted paths, duplicate receipt, stale plan, ambiguity and recovery.
    ops += 'reset admit prepare reserve begin accepted accepted admit prepare reserve begin uncertain not_sent prepare reserve cancel prepare reserve begin invalidate accepted recover'.split()
    for _ in range(200):
        ops.append('reset')
        ops.extend(rng.choice(OPS) for _ in range(64))
    expected = reference(ops)
    completed = subprocess.run([str(args.exe.resolve()), 'trace'], input='\n'.join(ops)+'\n',
                               text=True, capture_output=True, check=True, timeout=60)
    actual = [tuple(map(int, line.split())) for line in completed.stdout.splitlines()]
    if len(actual) != len(expected):
        raise AssertionError(f'trace size mismatch: {len(actual)} != {len(expected)}')
    for i, (a, e) in enumerate(zip(actual, expected)):
        if a != e:
            raise AssertionError(f'transition {i} {ops[i]}: native {a}, reference {e}')
    print(f'local retain-all differential transitions={len(expected)}; mismatches=0')


if __name__ == '__main__':
    main()
