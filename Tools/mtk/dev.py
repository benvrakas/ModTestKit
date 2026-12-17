"""Development loop for the kit itself on this workspace (D:\\SFMod): release a new build and put it on the D: server.

  dev.py release "<changelog line>"   bump the patch version, commit, push, package, GitHub pre-release
  dev.py install                      stop the D: server, install the newest kit build with SBM
  dev.py world [save.sav]             start the D: server on that save, or on a new creative world
  dev.py cycle "<changelog line>" [save.sav]   all three
  dev.py mods <mod> [<mod>...]        park every other server mod (SML and ModTestKit always stay) in Mods.parked
  dev.py mods restore                 move all parked mods back

New creative worlds have no power needs, no build cost and everything unlocked.
"""
import json, os, re, subprocess, sys, time

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SFMOD = r'D:\SFMod'
BUILD_TREE = os.path.join(SFMOD, r'SatisfactoryModLoader\Mods\ModTestKit')
SFMOD_PY = os.path.join(SFMOD, r'Tools\BuildScripts\sfmod.py')
SBM = os.path.join(SFMOD, r'Tools\SatisfactoryBlackMarket-cli.exe')
sys.path.insert(0, os.path.join(SFMOD, r'TestEnv\ds'))
import dsrun  # noqa: E402

CREATIVE = {k: 'True' for k in [
    'FG.GameRules.NoPower', 'FG.GameRules.DisableArachnidCreatures', 'FG.GameRules.NoUnlockCost', 'FG.GameRules.GiveAllTiers',
    'FG.GameRules.UnlockAllResearchSchematics', 'FG.GameRules.UnlockInstantAltRecipes',
    'FG.GameRules.UnlockAllResourceSinkSchematics', 'FG.PlayerRules.NoBuildCost', 'FG.PlayerRules.GodMode',
    'FG.PlayerRules.FlightMode']}


def run(cmd, cwd=None):
    print('>', ' '.join(cmd))
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    out = (r.stdout + r.stderr).strip().splitlines()
    print('\n'.join(out[-8:]))
    if r.returncode:
        sys.exit('failed: %s' % ' '.join(cmd))
    return out


def release(note):
    path = os.path.join(REPO, 'ModTestKit.uplugin')
    plugin = open(path, encoding='utf-8').read()
    old = re.search(r'"SemVersion": "(\d+)\.(\d+)\.(\d+)"', plugin)
    new = '%s.%s.%d' % (old.group(1), old.group(2), int(old.group(3)) + 1)
    plugin = plugin.replace('"SemVersion": "%s"' % '.'.join(old.groups()), '"SemVersion": "%s"' % new)
    plugin = plugin.replace('"VersionName": "%s"' % '.'.join(old.groups()), '"VersionName": "%s"' % new)
    open(path, 'w', encoding='utf-8').write(plugin)
    log = os.path.join(REPO, r'Docs\Release\Changelog.md')
    text = open(log, encoding='utf-8').read()
    text = text.replace('# Changelog\n\n', '# Changelog\n\n## %s\n\n- %s\n\n' % (new, note), 1)
    open(log, 'w', encoding='utf-8').write(text)
    run(['git', 'add', '-A'], REPO)
    run(['git', 'commit', '-q', '-m', 'ModTestKit %s: %s\n\nCo-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>' % (new, note)], REPO)
    run(['git', 'push', '-q'], REPO)
    run(['git', 'pull', '-q'], BUILD_TREE)
    run(['python', '-I', SFMOD_PY, 'package', 'ModTestKit', '--wait'])
    run(['python', '-I', SFMOD_PY, 'release', 'ModTestKit'])
    return new


def install():
    dsrun.stop()
    run([SBM, 'install', 'ModTestKit', '--on', 'Steam (D:)', '--prereleases', '--yes'])


MODS = os.path.join(dsrun.SERVER, r'FactoryGame\Mods')
PARKED = os.path.join(dsrun.SERVER, r'FactoryGame\Mods.parked')
ALWAYS = {'SML', 'ModTestKit'}


def mods(keep):
    """Parks server mods not in keep (other mods hook holograms and recipes and break a world built without players)."""
    dsrun.stop()
    if keep == ['restore']:
        keep = None
    os.makedirs(PARKED, exist_ok=True)
    for name in sorted(os.listdir(PARKED)):
        if keep is None or name in keep:
            os.rename(os.path.join(PARKED, name), os.path.join(MODS, name))
    if keep is not None:
        for name in sorted(os.listdir(MODS)):
            if name not in ALWAYS and name not in keep:
                os.rename(os.path.join(MODS, name), os.path.join(PARKED, name))
    print('mods:', ' '.join(sorted(os.listdir(MODS))))
    print('parked:', ' '.join(sorted(os.listdir(PARKED))) or '-')


def world(save=None):
    if save:
        import bench
        bench.boot(save)
        print('loaded')
        return
    dsrun.stop()
    for f in os.listdir(dsrun.SAVES):
        if f.endswith('.sav'):
            os.remove(os.path.join(dsrun.SAVES, f))
    if not dsrun.start():
        sys.exit('server did not start')
    r = dsrun.api('CreateNewGame', {'NewGameData': {
        'SessionName': 'MTK', 'MapName': '/Game/FactoryGame/Map/GameLevel01/Persistent_Level', 'StartingLocation': 'Grass Fields',
        'bSkipOnboarding': True, 'AdvancedGameSettings': CREATIVE, 'GameModeSettings': {}, 'CustomOptionsOnlyForModding': {}}})
    if r:
        sys.exit('CreateNewGame: %s' % json.dumps(r)[:300])
    for _ in range(120):
        if dsrun.LOADED in dsrun.log_text():
            break
        time.sleep(5)
    dsrun.api('ApplyServerOptions', {'UpdatedServerOptions': {'FG.DSAutoPause': 'False'}})
    print('new creative world loaded')


if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else ''
    if what == 'release':
        print('released', release(sys.argv[2]))
    elif what == 'install':
        install()
    elif what == 'world':
        world(sys.argv[2] if len(sys.argv) > 2 else None)
    elif what == 'mods':
        mods(sys.argv[2:])
    elif what == 'cycle':
        print('released', release(sys.argv[2]))
        install()
        world(sys.argv[3] if len(sys.argv) > 3 else None)
    else:
        print(__doc__)
