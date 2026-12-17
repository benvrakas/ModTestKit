"""Busy one-way oval: four stations of two freight platforms, six trains of a locomotive and two freight cars, each on a
vanilla timetable through all four stations. Trains queue behind each other at stations; no signals. Runs with
AutoTrains alone (dev.py mods AutoTrains) or with SmartTrains too (its trains then stay on their own timetables)."""
from _common import Rail, sample_trains, common_failures

DESCRIPTION = 'one-way oval, four stations, six trains on vanilla timetables: spacing and queueing at stations'
ORIGIN = (0, 0, 1500)
SECONDS = 600
ORDER = ['Alpha', 'Bravo', 'Charlie', 'Delta']  # the stations in the direction of travel


def build(kit, o):
    r = Rail(kit)
    x, y, z = o
    # Bottom straight runs east through Alpha and Bravo, the top runs west through Charlie and Delta.
    alpha = r.station('Alpha', (x + 250, y, z), 180, ['freight', 'freight'])
    bravo = r.station('Bravo', (x + 500, y, z), 180, ['freight', 'freight'])
    charlie = r.station('Charlie', (x + 450, y + 160, z), 0, ['freight', 'freight'])
    delta = r.station('Delta', (x + 200, y + 160, z), 0, ['freight', 'freight'])
    r.line((x, y, z), alpha['front']['at'], pieces=2)
    r.line(alpha['back']['at'], bravo['front']['at'], pieces=2)
    r.line(bravo['back']['at'], (x + 650, y, z), pieces=2)
    r.arc((x + 650, y + 80, z), 80, -90, 90, z)
    r.line((x + 650, y + 160, z), charlie['front']['at'], pieces=2)
    r.line(charlie['back']['at'], delta['front']['at'], pieces=2)
    r.line(delta['back']['at'], (x, y + 160, z), pieces=2)
    r.arc((x, y + 80, z), 80, 90, 270, z)
    cars = ['loco', 'freight', 'freight']
    # (place, yaw, next station): each train starts with the station ahead of it.
    starts = [((x + 150, y), 0, 'Alpha'), ((x + 380, y), 0, 'Bravo'), ((x + 600, y), 0, 'Charlie'),
              ((x + 560, y + 160), 180, 'Charlie'), ((x + 330, y + 160), 180, 'Delta'), ((x + 100, y + 160), 180, 'Alpha')]
    trains = []
    for i, ((tx, ty), yaw, first) in enumerate(starts):
        k = ORDER.index(first)
        trains.append(r.train('Busy %d' % (i + 1), (tx, ty, z), yaw, cars, stops=ORDER[k:] + ORDER[:k]))
    return {'stations': [alpha, bravo, charlie, delta], 'trains': trains, 'freeEnds': len(r.ends(near=o, radius=800))}


def sample(kit):
    return sample_trains(kit)


def check(built, samples):
    out = common_failures(samples, min_docks=4)
    if built['freeEnds']:
        out.append('%d free track ends (the loop should be closed)' % built['freeEnds'])
    return out
