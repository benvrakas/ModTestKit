"""Train bench on a copy of a real save (D: dedicated server): factories, belts and pipes frozen, platforms fed and
drained by the kit at the rates they had in the running factory.

  bench.py record <save.sav> [minutes]          full save, unfrozen, loading platforms emptied first: record every
                                                platform's belt and pipe rates
  bench.py run <save.sav> [minutes] [rates.json] frozen save, platforms replayed from the recorded rates; watch trains
  bench.py perf <save.sav>                      frame time unfrozen, then frozen (same session)

The save needs its own mods on the server (dev.py mods restore). Rates go next to the save as <save>.rates.json.
Reports go to D:\\SFMod\\TestEnv\\reports\\Bench\\.
"""
import json, os, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, r'D:\SFMod\TestEnv\ds')
import dsrun  # noqa: E402
from mtk import Kit  # noqa: E402

REPORTS = os.path.join(os.environ.get('MTK_REPORTS', r'D:\SFMod\TestEnv\reports'), 'Bench')


def rates_path(save):
    return os.path.splitext(save)[0] + '.rates.json'


def boot(save):
    """Starts the server with only this save and loads it by name (the server's own auto-load picks its last session)."""
    dsrun.stop()
    os.makedirs(dsrun.SAVES, exist_ok=True)
    for f in os.listdir(dsrun.SAVES):
        if f.endswith('.sav'):
            os.remove(os.path.join(dsrun.SAVES, f))
    name = os.path.splitext(os.path.basename(save))[0]
    shutil.copyfile(save, os.path.join(dsrun.SAVES, name + '.sav'))
    if not dsrun.start():
        sys.exit('server did not start')
    before = dsrun.log_text().count(dsrun.LOADED)
    try:
        dsrun.api('LoadGame', {'SaveName': name, 'EnableAdvancedGameSettings': False})
    except Exception:
        pass  # the call answers only when the load is done; a big save outlasts its timeout
    for _ in range(180):
        if dsrun.log_text().count(dsrun.LOADED) > before:
            break
        time.sleep(5)
    else:
        sys.exit('save did not load: %s' % save)
    dsrun.api('ApplyServerOptions', {'UpdatedServerOptions': {'FG.DSAutoPause': 'False'}})
    kit = Kit('ds')
    for _ in range(60):
        try:
            kit.call('ping')
            return kit
        except Exception:
            time.sleep(5)
    sys.exit('kit not reachable')


def perf(kit, seconds=30):
    kit.call('perf')
    time.sleep(seconds)
    return kit.call('perf', seconds=30)


def record(save, minutes=15.0):
    kit = boot(save)
    time.sleep(60)  # let the factory settle after the load
    # Full loading platforms hold their belts back; emptied, they show what the factory makes for them.
    for p in kit.call('platform_rates', on=True)['platforms']:
        if p['load']:
            kit.call('inv', id=p['id'], clear=True)
    kit.call('platform_rates', on=True)
    time.sleep(minutes * 60)
    platforms = kit.call('platform_rates')['platforms']
    kit.call('platform_rates', on=False)
    json.dump({'save': save, 'minutes': minutes, 'platforms': platforms}, open(rates_path(save), 'w'), indent=1)
    moving = [p for p in platforms if p['in'] or p['out']]
    print('%d platforms, %d with belt or pipe flow; rates: %s' % (len(platforms), len(moving), rates_path(save)))


def replay(kit, rates):
    flows = 0
    for p in rates['platforms']:
        if p['seconds'] < 60:
            continue  # not watched long enough unblocked (docked or full the whole time): no rate to replay
        for item, per_min in (p['in'] if p['load'] else p['out']).items():
            if per_min <= 0:
                continue
            args = {'id': p['id'], 'per_minute': round(per_min, 3)}
            args['fill' if p['load'] else 'drain'] = item
            kit.call('flow', args)
            flows += 1
    return flows


def sample(kit):
    trains = kit.call('trains')['trains']
    return {'t': round(time.time(), 1), 'perf': kit.call('perf'),
            'trains': [{'name': t['name'], 'error': t['error'], 'docked': t['docked'], 'speed': round(t['speed'], 1)}
                       for t in trains]}


def run(save, minutes=30.0, rates_file=None):
    rates = json.load(open(rates_file or rates_path(save)))
    kit = boot(save)
    kit.call('perf')
    frozen = kit.call('freeze', on=True)
    flows = replay(kit, rates)
    print('frozen %d of %d buildings; %d platform flows' % (frozen['frozen'], frozen['buildings'], flows))
    samples = []
    end = time.time() + minutes * 60
    while time.time() < end:
        time.sleep(15)
        samples.append(sample(kit))
    os.makedirs(REPORTS, exist_ok=True)
    out = os.path.join(REPORTS, 'bench-%s.json' % time.strftime('%Y%m%d-%H%M%S'))
    json.dump({'save': save, 'rates': rates_file or rates_path(save), 'frozen': frozen, 'flows': kit.call('flow')['flows'],
               'samples': samples}, open(out, 'w'), indent=1)
    fps = [s['perf']['fps'] for s in samples if s['perf']['frames']]
    print('report: %s; server fps median %.1f' % (out, sorted(fps)[len(fps) // 2] if fps else 0))


def perf_compare(save):
    kit = boot(save)
    time.sleep(60)
    before = perf(kit)
    frozen = kit.call('freeze', on=True)
    after = perf(kit)
    print('unfrozen: %.1f fps (avg %.1f ms, worst %.0f ms)' % (before['fps'], before['avgMs'], before['worstMs']))
    print('frozen %d of %d: %.1f fps (avg %.1f ms, worst %.0f ms)' % (frozen['frozen'], frozen['buildings'], after['fps'], after['avgMs'], after['worstMs']))


if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) >= 2 and a[0] == 'record':
        record(a[1], float(a[2]) if len(a) > 2 else 15.0)
    elif len(a) >= 2 and a[0] == 'run':
        run(a[1], float(a[2]) if len(a) > 2 else 30.0, a[3] if len(a) > 3 else None)
    elif len(a) >= 2 and a[0] == 'perf':
        perf_compare(a[1])
    else:
        print(__doc__)
