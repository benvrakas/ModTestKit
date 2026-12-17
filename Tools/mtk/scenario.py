"""Scenarios: small worlds built by script, then watched while the game runs them.

  scenario.py list [<Mod>]                             scenarios under Scenarios/<Mod>/
  scenario.py build <Mod>/<name> [x,y,z] [--on ds]      build one at an origin (m; default from the scenario)
  scenario.py run <Mod>/<name> [x,y,z] [--on ds] [--seconds N]   build, watch, check, write a report

A scenario is a Python file Scenarios/<Mod>/<name>.py with:
  DESCRIPTION = 'one line'
  ORIGIN = (x, y, z)                  default origin in metres
  SECONDS = 300                       default watch time
  def build(kit, origin): ...         builds it; returns any dict, passed on to check()
  def sample(kit): ...                optional: one observation (dict), taken every few seconds while watching
  def check(built, samples): ...      optional: list of failure strings ([] = pass)
Reports go to TestEnv/reports/<Mod>/<name>-<time>.json (D:\\SFMod\\TestEnv\\reports on this workspace); on the D: server
the logs written during the run are copied next to it (<name>-<time>-logs).
"""
import importlib.util, json, os, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from mtk import Kit  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
SCENARIOS = os.path.join(ROOT, 'Scenarios')
REPORTS = os.environ.get('MTK_REPORTS', r'D:\SFMod\TestEnv\reports')


def load(ref):
    mod, name = ref.split('/', 1)
    path = os.path.join(SCENARIOS, mod, name + '.py')
    spec = importlib.util.spec_from_file_location('scenario_%s_%s' % (mod, name), path)
    module = importlib.util.module_from_spec(spec)
    sys.path.insert(0, os.path.dirname(path))
    spec.loader.exec_module(module)
    return module


def listing(mod=None):
    for m in sorted(os.listdir(SCENARIOS)):
        if mod and m != mod:
            continue
        for f in sorted(os.listdir(os.path.join(SCENARIOS, m))):
            if f.endswith('.py') and not f.startswith('_'):
                s = load('%s/%s' % (m, f[:-3]))
                print('%s/%s  %s' % (m, f[:-3], getattr(s, 'DESCRIPTION', '')))


def build(ref, origin=None, target='ds'):
    s = load(ref)
    kit = Kit(target)
    origin = origin or getattr(s, 'ORIGIN', (0, 0, 1500))
    t = time.time()
    built = s.build(kit, tuple(origin))
    print('built %s at %s in %.0f s' % (ref, origin, time.time() - t))
    return s, kit, built


def watch(s, kit, built, seconds, every=5.0):
    samples = []
    end = time.time() + seconds
    while time.time() < end:
        if hasattr(s, 'sample'):
            o = s.sample(kit)
            o['t'] = round(time.time(), 1)
            samples.append(o)
        time.sleep(every)
    return samples


def keep_server_logs(since, out_dir):
    """Copies the D: server's log files written since `since` (its own and mods' subfolders) to out_dir."""
    sys.path.insert(0, r'D:\SFMod\TestEnv\ds')
    import dsrun
    logs = os.path.dirname(dsrun.LOG)
    for root, _, files in os.walk(logs):
        for f in files:
            src = os.path.join(root, f)
            if os.path.getmtime(src) >= since:
                dst = os.path.join(out_dir, os.path.relpath(src, logs))
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                shutil.copy2(src, dst)


def run(ref, origin=None, target='ds', seconds=None):
    started = time.time()
    s, kit, built = build(ref, origin, target)
    samples = watch(s, kit, built, seconds or getattr(s, 'SECONDS', 300))
    failures = s.check(built, samples) if hasattr(s, 'check') else []
    mod, name = ref.split('/', 1)
    out_dir = os.path.join(REPORTS, mod)
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, '%s-%s.json' % (name, time.strftime('%Y%m%d-%H%M%S')))
    json.dump({'scenario': ref, 'origin': origin, 'built': built, 'failures': failures, 'samples': samples},
              open(path, 'w', encoding='utf-8'), indent=1, default=str)
    print('%s: %s' % (ref, 'PASS' if not failures else 'FAIL'))
    for f in failures:
        print('  -', f)
    print('report:', path)
    if target == 'ds':
        keep_server_logs(started, path[:-len('.json')] + '-logs')
    return failures


def main(argv):
    if not argv or argv[0] not in ('list', 'build', 'run'):
        print(__doc__)
        return
    target, seconds, rest = 'ds', None, []
    i = 1
    while i < len(argv):
        if argv[i] == '--on':
            target = argv[i + 1]
            i += 2
        elif argv[i] == '--seconds':
            seconds = float(argv[i + 1])
            i += 2
        else:
            rest.append(argv[i])
            i += 1
    if argv[0] == 'list':
        listing(rest[0] if rest else None)
        return
    origin = tuple(float(c) for c in rest[1].split(',')) if len(rest) > 1 else None
    if argv[0] == 'build':
        build(rest[0], origin, target)
    else:
        sys.exit(1 if run(rest[0], origin, target, seconds) else 0)


if __name__ == '__main__':
    main(sys.argv[1:])
