"""D3 finite lifecycle reference; no payload, renderer, cache or IO authority."""
from dataclasses import dataclass, replace

MAX = (1 << 64) - 1


class Rejected(ValueError):
    pass


def require(condition):
    if not condition:
        raise Rejected("transition rejected")


@dataclass(frozen=True)
class Plan:
    session: str
    h: int
    f: int
    v: int
    attempt: int
    mode: str
    binding: bytes  # Abstract exact immutable input/config/authorization binding.


@dataclass(frozen=True)
class Receipt:
    plan: Plan
    outcome: str
    evidence: bytes  # Abstract trusted observation; not a real attestation.


@dataclass(frozen=True)
class State:
    session: str
    h: int = 0
    f: int = 0
    v: int = 0
    attempt: int = 0
    phase: str = "ready"
    pending: Plan | None = None
    last: Receipt | None = None


def admit(s):
    require(s.phase == "ready" and s.h < MAX)
    return replace(s, h=s.h + 1)


def prepare(s, mode, binding):
    require(s.phase == "ready" and s.f < s.h and s.attempt < MAX and s.v < MAX)
    require(mode in ("full", "projected") and type(binding) is bytes and 0 < len(binding) <= 64)
    return Plan(s.session, s.h, s.f, s.v, s.attempt + 1, mode, binding)


def reserve(s, plan):
    require(isinstance(plan, Plan) and plan == prepare(s, plan.mode, plan.binding))
    return replace(s, phase="reserved", attempt=plan.attempt, pending=plan, last=None)


def cancel(s, plan):
    require(s.phase == "reserved" and s.pending == plan)
    return replace(s, phase="ready", pending=None)


def begin(s, plan):
    require(s.phase == "reserved" and s.pending == plan)
    return replace(s, phase="sending")


def uncertain(s, plan):
    require(s.phase in ("sending", "uncertain") and s.pending == plan)
    return replace(s, phase="uncertain")


def finish(s, receipt):
    require(isinstance(receipt, Receipt) and receipt.outcome in ("accepted", "not_sent"))
    require(type(receipt.evidence) is bytes and 0 < len(receipt.evidence) <= 64)
    if s.phase == "ready" and s.last == receipt:
        return s
    require(s.phase in ("sending", "uncertain") and s.pending == receipt.plan)
    if receipt.outcome == "accepted":
        require(s.v < MAX)
        return replace(s, phase="ready", pending=None, last=receipt, f=s.h, v=s.v + 1)
    return replace(s, phase="ready", pending=None, last=receipt)


def invalidate(s):
    return replace(s, phase="blocked", last=None, attempt=min(s.attempt + 1, MAX))


@dataclass(frozen=True)
class Rebuild:
    session: str
    h: int
    f: int
    v: int
    attempt: int
    # Trusted event from host; true is NOT sufficient in a real adapter.
    fenced: bool
    full_confirmed: bool


def recover(s, proof):
    require(s.phase in ("uncertain", "blocked") and s.attempt < MAX and s.v < MAX)
    require(proof == Rebuild(s.session, s.h, s.f, s.v, s.attempt, True, True))
    return replace(s, phase="ready", pending=None, last=None, f=s.h, v=s.v + 1, attempt=s.attempt + 1)
