"""Screenshots in the game client: load a save, put the camera somewhere, open a building's menu, capture.

  shots.py <plan.json> [--out DIR]

A plan is {"save": "<save name without .sav>" (optional: skip to use the loaded world), "shots": [...]}, each shot
{"name", "view": {"at": [x,y,z], "look_at": [x,y,z]} (optional), "open": "<actor id>" (optional),
 "widget": "<widget class or path>" (optional), "tab": "<tab title to click>" (optional), "chat": "<chat command as the player>" (optional), "ui": true, "wait": 2}. Shots are written to the client's
Saved\\ModTestKit\\Screenshots and copied to --out.
"""
import json, os, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from mtk import Kit, KitError  # noqa: E402


def wait_for_kit(kit, minutes=10):
    end = time.time() + minutes * 60
    while time.time() < end:
        try:
            kit.call('ping')
            return
        except Exception:
            time.sleep(5)
    sys.exit('client kit not reachable')


def wait_for_player(kit, minutes=10):
    """After a load the local player exists once view accepts a call."""
    end = time.time() + minutes * 60
    while time.time() < end:
        try:
            kit.call('view')
            return
        except Exception:
            time.sleep(5)
    sys.exit('no local player after loading')


def take(kit, shot, out_dir):
    if 'view' in shot:
        kit.call('view', shot['view'])
    kit.call('ui_close')
    if 'open' in shot:
        args = {'id': shot['open']}
        if 'widget' in shot:
            args['widget'] = shot['widget']
        kit.call('ui_open', args)
    if 'chat' in shot:
        kit.call('ui_chat', text=shot['chat'])
    if 'tab' in shot:
        time.sleep(1)
        kit.call('ui_click', text=shot['tab'])
    time.sleep(shot.get('wait', 2))
    path = kit.call('screenshot', name=shot['name'], ui=shot.get('ui', True))['path']
    time.sleep(2)
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
        shutil.copy(path, os.path.join(out_dir, os.path.basename(path)))
    print('shot', shot['name'], path)


def main(argv):
    if not argv:
        print(__doc__)
        return
    plan = json.load(open(argv[0], encoding='utf-8'))
    out_dir = argv[argv.index('--out') + 1] if '--out' in argv else None
    kit = Kit('client')
    wait_for_kit(kit)
    if plan.get('save'):
        kit.call('load_save', name=plan['save'])
        time.sleep(30)
        wait_for_kit(kit)
    wait_for_player(kit)
    time.sleep(plan.get('settle', 20))
    for shot in plan['shots']:
        try:
            take(kit, shot, out_dir)
        except KitError as e:
            print('shot', shot['name'], 'failed:', e)
    kit.call('ui_close')


if __name__ == '__main__':
    main(sys.argv[1:])
