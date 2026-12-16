"""The two-station oval with the factory frozen: Alpha's platforms are filled and Bravo's drained by the kit."""
from _common import sample_trains, common_failures
import loop_two_stations as loop

DESCRIPTION = 'oval, factory frozen, Alpha filled with cement 120/min per platform, Bravo drained; trains carry it'
ORIGIN = (0, 0, 1500)
SECONDS = 300


def build(kit, o):
    built = loop.build(kit, o)
    kit.call('freeze', on=True)
    alpha, bravo = built['stations']
    for p in alpha['platforms']:
        kit.call('platform', id=p, load=True)
        kit.call('flow', id=p, fill='Desc_Cement_C', per_minute=120)
    for p in bravo['platforms']:
        kit.call('platform', id=p, load=False)
        kit.call('flow', id=p, drain='any', per_minute=600)
    return built


def sample(kit):
    s = sample_trains(kit)
    s['flows'] = {f['id']: f['moved'] for f in kit.call('flow')['flows']}
    return s


def check(built, samples):
    out = common_failures(samples, min_docks=2)
    bravo = built['stations'][1]['platforms']
    delivered = sum(v for k, v in samples[-1]['flows'].items() if k in bravo)
    if delivered <= 0:
        out.append('nothing reached Bravo (drained %d)' % delivered)
    return out
