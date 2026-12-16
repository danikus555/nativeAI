"""Offline reference selector. Synthetic fixtures only; not a runtime controller."""
from dataclasses import dataclass
from math import isfinite
from statistics import median


@dataclass(frozen=True)
class Trial:
    candidate: str
    signature: str
    decode: float
    cpu: float
    ttft: float
    tokens: int = 256
    admitted: bool = True
    completed: bool = True
    thermal: str = 'nominal'
    pressure: str = 'normal'
    swap_delta_mib: float = 0
    fresh: bool = True
    backend: str = 'cpu'
    verified: bool = True
    gpu_load: float | None = None


def recommend(trials, signature, gpu_cap=60.0):
    groups = {}
    for t in trials:
        groups.setdefault(t.candidate, []).append(t)
    eligible, rejected = {}, {}
    for name, rows in groups.items():
        def valid(t):
            return (t.signature == signature and t.fresh and t.admitted and t.completed
                    and t.tokens == 256 and t.thermal == 'nominal' and t.pressure == 'normal'
                    and t.backend in ('cpu', 'metal') and t.verified
                    and all(isinstance(v, (int, float)) and isfinite(v) for v in
                            (t.decode, t.cpu, t.ttft, t.swap_delta_mib))
                    and t.decode > 0 and 0 <= t.cpu <= 100 and t.ttft > 0
                    and t.swap_delta_mib <= 128)
        if len(rows) < 3 or not all(valid(t) for t in rows):
            rejected[name] = 'insufficient repetitions or invalid/unsafe trial'
            continue
        speeds = [t.decode for t in rows]
        if max(speeds) / min(speeds) > 1.15 or len({t.backend for t in rows}) != 1:
            rejected[name] = 'unstable or inconsistent candidate'
            continue
        # Conservative nearest-rank p95 for a small sample; no confidence claim.
        latencies = sorted(t.ttft for t in rows)
        p95 = latencies[(95 * len(rows) + 99) // 100 - 1]
        gpu_ok = rows[0].backend == 'cpu' or all(
            isinstance(t.gpu_load, (int, float)) and isfinite(t.gpu_load)
            and 0 <= t.gpu_load <= gpu_cap for t in rows)
        eligible[name] = dict(speed=median(speeds), cpu=median(t.cpu for t in rows),
                              ttft=p95, reps=len(rows), gpu_ok=gpu_ok)
    if not eligible:
        return {'profiles': {}, 'evidence': eligible, 'rejected': rejected}
    fastest = min(eligible, key=lambda n: (-eligible[n]['speed'], eligible[n]['cpu'], n))
    best = eligible[fastest]
    profiles = {'performance': fastest}
    for profile, fraction, latency_factor in [('balanced', .95, 1.25), ('eco', .75, 2)]:
        candidates = [n for n, e in eligible.items() if e['gpu_ok']
                      and e['speed'] >= fraction * best['speed']
                      and e['ttft'] <= latency_factor * best['ttft']]
        if candidates:
            profiles[profile] = min(candidates, key=lambda n: (eligible[n]['cpu'], -eligible[n]['speed'], n))
    return {'profiles': profiles, 'evidence': eligible, 'rejected': rejected}
