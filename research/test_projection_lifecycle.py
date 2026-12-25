import unittest
from dataclasses import replace
from projection_lifecycle import (
    MAX, State, Receipt, Rebuild, Rejected, admit, prepare, reserve, cancel,
    begin, uncertain, finish, invalidate, recover,
)


def ready():
    return admit(State("session-A"))


def reserved():
    s = ready()
    p = prepare(s, "projected", b"bound")
    return reserve(s, p), p


def proof(s):
    return Rebuild(s.session, s.h, s.f, s.v, s.attempt, True, True)


class Tests(unittest.TestCase):
    def test_prepare_read_only(self):
        s = ready()
        self.assertEqual(prepare(s, "full", b"a"), prepare(s, "full", b"a"))
        self.assertEqual(s, State("session-A", h=1))
        with self.assertRaises(Rejected):
            prepare(State("session-A"), "full", b"a")

    def test_stale_foreign(self):
        s = ready()
        p = prepare(s, "projected", b"a")
        for other in (admit(s), replace(s, session="session-B"), replace(s, v=1), replace(s, attempt=1)):
            with self.assertRaises(Rejected):
                reserve(other, p)

    def test_reservation_exclusive(self):
        s, p = reserved()
        for call in (lambda: admit(s), lambda: reserve(s, p), lambda: prepare(s, "full", b"a")):
            with self.assertRaises(Rejected):
                call()

    def test_cancel_and_retry(self):
        s, p = reserved()
        r = cancel(s, p)
        self.assertEqual((r.h, r.f, r.v), (1, 0, 0))
        with self.assertRaises(Rejected):
            reserve(r, p)
        self.assertEqual(prepare(r, "full", b"a").attempt, p.attempt + 1)

    def test_commit_exactly_once_local(self):
        s, p = reserved()
        receipt = Receipt(p, "accepted", b"ack")
        with self.assertRaises(Rejected):
            finish(s, receipt)
        s = finish(begin(s, p), receipt)
        self.assertEqual((s.h, s.f, s.v), (1, 1, 1))
        self.assertIs(finish(s, receipt), s)
        with self.assertRaises(Rejected):
            finish(s, replace(receipt, evidence=b"other"))

    def test_not_sent_preserves_backlog(self):
        s, p = reserved()
        s = finish(begin(s, p), Receipt(p, "not_sent", b"proof"))
        self.assertEqual((s.h, s.f, s.v), (1, 0, 0))
        s = admit(s)
        p = prepare(s, "full", b"new")
        self.assertEqual((p.f, p.h), (0, 2))

    def test_ambiguity(self):
        s, p = reserved()
        s = uncertain(begin(s, p), p)
        self.assertEqual(uncertain(s, p), s)
        for call in (lambda: cancel(s, p), lambda: admit(s), lambda: begin(s, p), lambda: prepare(s, "full", b"a")):
            with self.assertRaises(Rejected):
                call()
        self.assertEqual(finish(s, Receipt(p, "accepted", b"ack")).f, 1)

    def test_foreign_receipt(self):
        s, p = reserved()
        s = begin(s, p)
        for other in (replace(p, session="B"), replace(p, binding=b"wrong"), replace(p, attempt=99)):
            with self.assertRaises(Rejected):
                finish(s, Receipt(other, "accepted", b"ack"))

    def test_invalidation(self):
        s, p = reserved()
        s = invalidate(begin(s, p))
        self.assertEqual(invalidate(s).attempt, s.attempt + 1)
        with self.assertRaises(Rejected):
            finish(s, Receipt(p, "accepted", b"ack"))
        with self.assertRaises(Rejected):
            admit(s)

    def test_recovery(self):
        s, p = reserved()
        s = invalidate(begin(s, p))
        for bad in (replace(proof(s), fenced=False), replace(proof(s), full_confirmed=False), replace(proof(s), h=0), replace(proof(s), session="B")):
            with self.assertRaises(Rejected):
                recover(s, bad)
        r = recover(s, proof(s))
        self.assertEqual((r.phase, r.h, r.f, r.v, r.attempt), ("ready", 1, 1, 1, 3))
        with self.assertRaises(Rejected):
            finish(r, Receipt(p, "accepted", b"ack"))
        with self.assertRaises(Rejected):
            recover(r, proof(s))

    def test_stale_recovery_after_new_invalidation(self):
        s = invalidate(ready())
        old = proof(s)
        s = invalidate(s)
        with self.assertRaises(Rejected):
            recover(s, old)
        self.assertEqual(recover(s, proof(s)).f, s.h)

    def test_counter_exhaustion(self):
        for s in (replace(ready(), attempt=MAX), replace(ready(), v=MAX)):
            with self.assertRaises(Rejected):
                prepare(s, "full", b"a")
            blocked = invalidate(s)
            with self.assertRaises(Rejected):
                recover(blocked, proof(blocked))
        with self.assertRaises(Rejected):
            admit(State("A", h=MAX))

    def test_invalid_arguments(self):
        s = ready()
        for mode, binding in (("bad", b"a"), ("full", b""), ("full", b"x" * 65), ("full", "a")):
            with self.assertRaises(Rejected):
                prepare(s, mode, binding)
        s, p = reserved()
        with self.assertRaises(Rejected):
            finish(begin(s, p), Receipt(p, "accepted", b""))

    def test_finite_exploration(self):
        # All reachable states up to nine events with small abstract input alphabet.
        states = {State("A")}
        frontier = states.copy()
        transitions = rejected = 0
        for _ in range(9):
            new = set()
            for s in frontier:
                plans = [s.pending, replace(s.pending, session="B")] if s.pending else []
                for mode in ("full", "projected"):
                    try:
                        plans.append(prepare(s, mode, b"a"))
                    except Rejected:
                        pass
                calls = [("admit", lambda: admit(s)), ("invalidate", lambda: invalidate(s)),
                         ("recover", lambda: recover(s, proof(s))),
                         ("bad_recover", lambda: recover(s, replace(proof(s), fenced=False)))]
                if s.last:
                    calls.append(("finish", lambda: finish(s, s.last)))
                for p in plans:
                    calls.extend([
                        ("reserve", lambda p=p: reserve(s, p)), ("begin", lambda p=p: begin(s, p)),
                        ("cancel", lambda p=p: cancel(s, p)), ("uncertain", lambda p=p: uncertain(s, p)),
                        ("finish", lambda p=p: finish(s, Receipt(p, "accepted", b"ack"))),
                        ("finish", lambda p=p: finish(s, Receipt(p, "not_sent", b"proof"))),
                    ])
                for event, call in calls:
                    before = hash(s)
                    try:
                        t = call()
                    except Rejected:
                        rejected += 1
                        self.assertEqual(hash(s), before)
                        continue
                    transitions += 1
                    self.assertEqual(hash(s), before)
                    self.assertEqual(t.session, s.session)
                    self.assertTrue(0 <= t.f <= t.h)
                    self.assertGreaterEqual(t.h, s.h)
                    self.assertGreaterEqual(t.f, s.f)
                    self.assertGreaterEqual(t.v, s.v)
                    self.assertGreaterEqual(t.attempt, s.attempt)
                    if t.h != s.h:
                        self.assertEqual((event, s.phase, t.h - s.h), ("admit", "ready", 1))
                    if t.v != s.v or t.f != s.f:
                        self.assertIn(event, ("finish", "recover"))
                        self.assertEqual((t.phase, t.f, t.v), ("ready", t.h, s.v + 1))
                    if s.phase == "blocked" and t.phase == "ready":
                        self.assertEqual(event, "recover")
                    if t.phase == "ready":
                        self.assertIsNone(t.pending)
                    if t.phase in ("reserved", "sending", "uncertain"):
                        self.assertIsNotNone(t.pending)
                        self.assertEqual((t.pending.session, t.pending.h, t.pending.f, t.pending.v, t.pending.attempt),
                                         (t.session, t.h, t.f, t.v, t.attempt))
                    if t not in states:
                        new.add(t)
            states |= new
            frontier = new
        self.assertGreater(len(states), 100)
        print(f"Finite exploration: {len(states)} states, {transitions} accepted and {rejected} rejected transitions")


if __name__ == "__main__":
    unittest.main(verbosity=2)
