"""SmartTrains GitHub issue 8, variant: the second supplier of two items also serves a second consumer of those two.
One-way oval: Supply A loads all six items, Supply B loads two of them; the six-item consumer and a two-item consumer
sit on the top straight. Two six-car trains and one two-car train. Supply B's output is shared by two services.
Factories are stand-ins that run for a warm-up and are then frozen; the kit fills and drains the platforms.
Run with the D: server on the clean mod set (dev.py mods AutoTrains SmartTrains)."""
import time
from _common import Rail, sample_trains, dock_counts
from factory import Factory

DESCRIPTION = 'SmartTrains issue 8b: Supply B shares two items between the six-item consumer and a two-item consumer'
ORIGIN = (0, 0, 1500)
WARMUP = 90  # seconds the stand-in factories run before the freeze
SECONDS = 900
R = '/Game/FactoryGame/Recipes/Constructor/%s.%s_C'
ITEMS = [('Desc_IronPlate_C', R % ('Recipe_IronPlate', 'Recipe_IronPlate'), 'Desc_IronIngot_C'),
         ('Desc_IronRod_C', R % ('Recipe_IronRod', 'Recipe_IronRod'), 'Desc_IronIngot_C'),
         ('Desc_IronScrew_C', R % ('Recipe_Screw', 'Recipe_Screw'), 'Desc_IronRod_C'),
         ('Desc_Wire_C', R % ('Recipe_Wire', 'Recipe_Wire'), 'Desc_CopperIngot_C'),
         ('Desc_Cable_C', R % ('Recipe_Cable', 'Recipe_Cable'), 'Desc_Wire_C'),
         ('Desc_Cement_C', R % ('Recipe_Concrete', 'Recipe_Concrete'), 'Desc_Stone_C')]
SHARED = [0, 1]  # the items Supply B loads and the second consumer takes
PRELOAD = 50
EAST = 650  # x of the oval's east end [m]


def build(kit, o):
    r, f = Rail(kit), Factory(kit)
    x, y, z = o
    # Bottom straight runs east through Supply B then Supply A; the top runs west through Consumer 2 then the consumer.
    supply_b = r.station('Supply B', (x + 180, y, z), 180, ['freight'] * len(SHARED))
    supply_a = r.station('Supply A', (x + 380, y, z), 180, ['freight'] * len(ITEMS))
    consumer2 = r.station('Consumer 2', (x + 300, y + 160, z), 0, ['freight'] * len(SHARED))
    consumer = r.station('Consumer', (x + 100, y + 160, z), 0, ['freight'] * len(ITEMS))
    r.line((x, y, z), supply_b['front']['at'], pieces=2)
    r.line(supply_b['back']['at'], supply_a['front']['at'])
    r.line(supply_a['back']['at'], (x + EAST, y, z), pieces=3)
    r.arc((x + EAST, y + 80, z), 80, -90, 90, z)
    r.line((x + EAST, y + 160, z), consumer2['front']['at'], pieces=4)
    r.line(consumer2['back']['at'], consumer['front']['at'])
    r.line(consumer['back']['at'], (x, y + 160, z))
    r.arc((x, y + 80, z), 80, 90, 270, z)
    supplied = [(p, ITEMS[i]) for i, p in enumerate(supply_a['platforms'])]
    supplied += [(p, ITEMS[i]) for i, p in zip(SHARED, supply_b['platforms'])]
    consumed = list(zip(consumer['platforms'], ITEMS)) + [(p, ITEMS[i]) for i, p in zip(SHARED, consumer2['platforms'])]
    for p, (item, recipe, ingredient) in supplied:
        kit.call('platform', id=p, load=True)
        f.feed(p, recipe, ingredient)
    for p, _ in consumed:
        kit.call('platform', id=p, load=False)
        f.drain(p)
    # The stand-ins run until their productivity is measured, then freeze holding it, as on a real save.
    time.sleep(WARMUP)
    kit.call('freeze', on=True)
    # After the freeze, so the frozen belts keep it: what a consumer platform holds tells set-up its item.
    for p, (item, _, _) in consumed:
        kit.call('inv', id=p, add=[[item, PRELOAD]])
    six = ['loco'] + ['freight'] * len(ITEMS)
    trains = [r.train('Six 1', (x + 530, y + 160, z), 180, six, stops=['Supply A', 'Supply B', 'Consumer']),
              r.train('Six 2', (x + 130, y, z), 0, six, stops=['Supply A', 'Supply B', 'Consumer']),
              r.train('Two 1', (x + 260, y, z), 0, ['loco'] + ['freight'] * len(SHARED), stops=['Supply B', 'Consumer 2'])]
    setup = kit.call('chat', text='/st setup all apply')['replies']
    time.sleep(60)
    setup += kit.call('chat', text='/st monitor')['replies']
    migrate = kit.call('chat', text='/st migrate preview')['replies']
    migrate += kit.call('chat', text='/st migrate apply all confirm')['replies']
    for p, (item, _, _) in supplied:
        kit.call('flow', id=p, fill=item, per_minute=30)
    for p, _ in consumed:
        kit.call('flow', id=p, drain='any', per_minute=120)
    return {'consumer': consumer, 'consumer2': consumer2, 'supplyA': supply_a, 'supplyB': supply_b, 'trains': trains,
            'setup': setup, 'migrate': migrate}


def sample(kit):
    s = sample_trains(kit)
    s['flows'] = {f['id']: f['moved'] for f in kit.call('flow')['flows']}
    s['monitor'] = kit.call('chat', text='/st monitor')['replies']
    return s


def check(built, samples):
    out = []
    moved = samples[-1]['flows']
    consumed = [('Consumer', p, ITEMS[i][0]) for i, p in enumerate(built['consumer']['platforms'])]
    consumed += [('Consumer 2', p, ITEMS[i][0]) for i, p in zip(SHARED, built['consumer2']['platforms'])]
    for station, p, item in consumed:
        if moved.get(p, 0) - PRELOAD <= 0:
            out.append('%s never reached %s (%s)' % (item, station, p))
    if out:
        out.append('docks: %s' % dock_counts(samples))
        out.extend('monitor: ' + line for line in samples[-1]['monitor'])
    return out
