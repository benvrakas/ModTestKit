"""Two stations on a one-way oval, two trains of a locomotive and two freight cars running Alpha <-> Bravo."""
from _common import Rail, sample_trains, common_failures

DESCRIPTION = 'one-way oval, two stations with two freight platforms each, two trains'
ORIGIN = (0, 0, 1500)
SECONDS = 300


def build(kit, o):
    r = Rail(kit)
    x, y, z = o
    # Bottom straight runs east, top straight runs west; each station's stop end faces its direction of travel.
    alpha = r.station('Alpha', (x + 300, y, z), 180, ['freight', 'freight'])
    bravo = r.station('Bravo', (x + 100, y + 120, z), 0, ['freight', 'freight'])
    r.line((x, y, z), alpha['front']['at'], pieces=3)
    r.line(alpha['back']['at'], (x + 400, y, z))
    r.arc((x + 400, y + 60, z), 60, -90, 90, z)
    r.line((x + 400, y + 120, z), bravo['front']['at'], pieces=3)
    r.line(bravo['back']['at'], (x, y + 120, z))
    r.arc((x, y + 60, z), 60, 90, 270, z)
    t1 = r.train('Loop 1', (x + 150, y, z), 0, ['loco', 'freight', 'freight'], stops=['Alpha', 'Bravo'])
    t2 = r.train('Loop 2', (x + 330, y + 120, z), 180, ['loco', 'freight', 'freight'], stops=['Bravo', 'Alpha'])
    return {'stations': [alpha, bravo], 'trains': [t1, t2], 'freeEnds': len(r.ends(near=o, radius=600))}


def sample(kit):
    return sample_trains(kit)


def check(built, samples):
    out = common_failures(samples, min_docks=2)
    if built['freeEnds']:
        out.append('%d free track ends (the loop should be closed)' % built['freeEnds'])
    return out
