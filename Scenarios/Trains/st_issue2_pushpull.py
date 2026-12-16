"""SmartTrains GitHub issue 2: a push-pull train between two stations with empty platforms in the middle and at the end
is never given a service. Layout and consist as reported: Alpha unloads Steel Beams on its first two platforms, Beta
loads them on its fourth and fifth; each station is Station, freight x2, empty, freight x2, empty; the train is a
locomotive, five freight cars and a rear locomotive facing backwards. Factories are stand-ins that run for a warm-up and are then frozen (a constructor
making Steel Beams for Beta, storage for Alpha) so SmartTrains reads rates from them; the kit moves the beams.
Run with the D: server on the clean mod set (dev.py mods AutoTrains SmartTrains)."""
from _common import Rail, sample_trains, dock_counts
from factory import Factory
import time

DESCRIPTION = 'SmartTrains issue 2: push-pull train, stations with empty platforms; is it scheduled?'
ORIGIN = (0, 0, 1500)
WARMUP = 90  # seconds the stand-in factories run before the freeze
SECONDS = 420
BEAM = '/Game/FactoryGame/Recipes/Constructor/Recipe_SteelBeam.Recipe_SteelBeam_C'
LAYOUT = ['freight', 'freight', 'empty', 'freight', 'freight', 'empty']


def build(kit, o):
    r, f = Rail(kit), Factory(kit)
    x, y, z = o
    alpha = r.station('Alpha', (x, y, z), 0, LAYOUT)
    beta = r.station('Beta', (x + 400, y, z), 180, LAYOUT)
    r.line(alpha['front']['at'], beta['front']['at'], pieces=2)
    demand = alpha['platforms'][0:2]
    supply = beta['platforms'][3:5]
    for p in demand:
        kit.call('platform', id=p, load=False)
        f.drain(p)
    for p in supply:
        kit.call('platform', id=p, load=True)
        f.feed(p, BEAM, 'Desc_SteelIngot_C')
    # The stand-ins run until their productivity is measured, then freeze holding it, as on a real save.
    time.sleep(WARMUP)
    kit.call('freeze', on=True)
    train = r.train('Pushpull 1', (x + 260, y, z), 0, ['loco'] + ['freight'] * 5 + ['loco_r'], stops=['Beta', 'Alpha'],
                    self_driving=True)
    # SmartTrains' set-up goes by what a platform holds when its factory makes nothing (storage), as on real saves.
    for p in demand:
        kit.call('inv', id=p, add=[['Desc_SteelPlate_C', 50]])
    setup = kit.call('chat', text='/st setup all apply')['replies']
    for _ in range(24):  # set-up runs a few stations per moment
        time.sleep(5)
        monitor = kit.call('chat', text='/st monitor')['replies']
        if any(l.startswith('1 consumers') for l in monitor):
            break
    setup += monitor
    migrate = kit.call('chat', text='/st migrate preview')['replies']
    migrate += kit.call('chat', text='/st migrate apply all confirm')['replies']
    for p in supply:
        kit.call('flow', id=p, fill='Desc_SteelPlate_C', per_minute=15)
    for p in demand:
        kit.call('flow', id=p, drain='any', per_minute=60)
    return {'alpha': alpha, 'beta': beta, 'train': train, 'setup': setup, 'migrate': migrate}


def sample(kit):
    s = sample_trains(kit)
    s['monitor'] = kit.call('chat', text='/st monitor')['replies']
    return s


def check(built, samples):
    out = []
    first = samples[-1]['monitor'][0] if samples[-1]['monitor'] else ''
    if not first.startswith('1 managed trains: 1 on their service'):
        out.append('SmartTrains does not run Pushpull 1 on a service: ' + first)
    docks = sum(dock_counts(samples).values())  # the only train; SmartTrains renames it after its service
    if docks < 2:
        out.append('Pushpull 1 docked %d times (a served push-pull train docks at Beta and Alpha)' % docks)
    if out:
        out.extend('monitor: ' + line for line in samples[-1]['monitor'])
    return out
