"""Shared pieces for train scenarios: observation of every train, and checks most scenarios share."""
from rail import Rail  # noqa: F401  (scenarios import Rail from here)

STUCK_SECONDS = 120  # a self-driving train standing undocked this long counts as stuck


def sample_trains(kit):
    trains = kit.call('trains')['trains']
    return {'trains': [{'name': t['name'], 'error': t['error'], 'docked': t['docked'], 'speed': round(t['speed'], 1),
                        'at': t['vehicles'][0]['at'] if t['vehicles'] else None} for t in trains]}


def dock_counts(samples):
    """Times each train went from undocked to docked."""
    counts, was = {}, {}
    for s in samples:
        for t in s['trains']:
            if t['docked'] and not was.get(t['name']):
                counts[t['name']] = counts.get(t['name'], 0) + 1
            was[t['name']] = t['docked']
    return counts


def common_failures(samples, min_docks=1):
    """Errors reported, trains standing still undocked, and trains that docked fewer than min_docks times."""
    out = []
    if not samples:
        return ['no samples']
    names = [t['name'] for t in samples[-1]['trains']]
    for n in names:
        errors = sorted({t['error'] for s in samples for t in s['trains'] if t['name'] == n and t['error']})
        if errors:
            out.append('%s reported self-driving errors %s' % (n, errors))
        still, longest = None, 0
        for s in samples:
            t = next((t for t in s['trains'] if t['name'] == n), None)
            if t and not t['docked'] and abs(t['speed']) < 0.1:
                still = still if still is not None else s['t']
                longest = max(longest, s['t'] - still)
            else:
                still = None
        if longest >= STUCK_SECONDS:
            out.append('%s stood undocked for %.0f s' % (n, longest))
    docks = dock_counts(samples)
    for n in names:
        if docks.get(n, 0) < min_docks:
            out.append('%s docked %d times (want at least %d)' % (n, docks.get(n, 0), min_docks))
    return out
