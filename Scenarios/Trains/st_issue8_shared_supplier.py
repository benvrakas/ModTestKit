"""SmartTrains GitHub issue 8: a consumer of six items gets four; the reporter suspects a second station that supplies
two of the same items. One-way oval: Supply A loads all six items, Supply B loads two of them, the consumer unloads
all six; two trains of a locomotive and six freight cars. Factories are stand-ins that run for a warm-up and are then frozen (a constructor per supplied
platform, storage behind the consumer's platforms); the kit fills and drains the platforms.
Run with the D: server on the clean mod set (dev.py mods AutoTrains SmartTrains)."""
import time
from _common import Rail, sample_trains, dock_counts
from factory import Factory

DESCRIPTION = 'SmartTrains issue 8: six-item consumer, a second supplier of two items; do all six arrive?'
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
SHARED = [0, 1]  # the items Supply B loads as well
PRELOAD = 50


def build(kit, o):
    r, f = Rail(kit), Factory(kit)
    x, y, z = o
    # Bottom straight runs east through Supply B then Supply A; the top runs west through the consumer.
    supply_b = r.station('Supply B', (x + 180, y, z), 180, ['freight'] * len(SHARED))
    supply_a = r.station('Supply A', (x + 380, y, z), 180, ['freight'] * len(ITEMS))
    consumer = r.station('Consumer', (x + 100, y + 160, z), 0, ['freight'] * len(ITEMS))
    r.line((x, y, z), supply_b['front']['at'], pieces=2)
    r.line(supply_b['back']['at'], supply_a['front']['at'])
    r.line(supply_a['back']['at'], (x + 450, y, z))
    r.arc((x + 450, y + 80, z), 80, -90, 90, z)
    r.line((x + 450, y + 160, z), consumer['front']['at'], pieces=3)
    r.line(consumer['back']['at'], (x, y + 160, z))
    r.arc((x, y + 80, z), 80, 90, 270, z)
    supplied = [(p, ITEMS[i]) for i, p in enumerate(supply_a['platforms'])]
    supplied += [(p, ITEMS[i]) for i, p in zip(SHARED, supply_b['platforms'])]
    for p, (item, recipe, ingredient) in supplied:
        kit.call('platform', id=p, load=True)
        f.feed(p, recipe, ingredient)
    for p, (item, _, _) in zip(consumer['platforms'], ITEMS):
        kit.call('platform', id=p, load=False)
        f.drain(p)
    # The stand-ins run until their productivity is measured, then freeze holding it, as on a real save.
    time.sleep(WARMUP)
    kit.call('freeze', on=True)
    # After the freeze, so the frozen belts keep it: what a consumer platform holds tells set-up its item.
    for p, (item, _, _) in zip(consumer['platforms'], ITEMS):
        kit.call('inv', id=p, add=[[item, PRELOAD]])
    cars = ['loco'] + ['freight'] * len(ITEMS)
    trains = [r.train('Six 1', (x + 330, y + 160, z), 180, cars, stops=['Supply A', 'Supply B', 'Consumer']),
              r.train('Six 2', (x + 130, y, z), 0, cars, stops=['Supply A', 'Supply B', 'Consumer'])]
    setup = kit.call('chat', text='/st setup all apply')['replies']
    time.sleep(60)
    setup += kit.call('chat', text='/st monitor')['replies']
    migrate = kit.call('chat', text='/st migrate preview')['replies']
    migrate += kit.call('chat', text='/st migrate apply all confirm')['replies']
    for p, (item, _, _) in supplied:
        kit.call('flow', id=p, fill=item, per_minute=30)
    for p in consumer['platforms']:
        kit.call('flow', id=p, drain='any', per_minute=120)
    return {'consumer': consumer, 'supplyA': supply_a, 'supplyB': supply_b, 'trains': trains, 'setup': setup, 'migrate': migrate}


def sample(kit):
    s = sample_trains(kit)
    s['flows'] = {f['id']: f['moved'] for f in kit.call('flow')['flows']}
    s['monitor'] = kit.call('chat', text='/st monitor')['replies']
    return s


def check(built, samples):
    out = []
    moved = samples[-1]['flows']
    for p, (item, _, _) in zip(built['consumer']['platforms'], ITEMS):
        delivered = moved.get(p, 0) - PRELOAD
        if delivered <= 0:
            out.append('%s never reached the consumer (%s)' % (item, p))
    docks = dock_counts(samples)
    if out:
        out.append('docks: %s' % docks)
        out.extend('monitor: ' + line for line in samples[-1]['monitor'])
    return out
