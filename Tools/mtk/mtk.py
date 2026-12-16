"""Mod Test Kit client: talks to the kit's control endpoint in a running game or dedicated server.

  mtk.py <target> help                      list the commands the running kit knows
  mtk.py <target> <command> [json args]     run one command, print its JSON result
  mtk.py <target> scenario <file.json>      build a scenario file (see Docs/Scenarios.md)

<target> is a name from TARGETS below (ds = local dedicated server, client = the game on this PC) or host:port.
As a library: Kit('ds').call('find', cls='Station').
"""
import json, os, sys, urllib.error, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
LOCAL = os.environ.get('LOCALAPPDATA', '')
# Port and the token file the kit writes in the game's Saved folder.
TARGETS = {
    'ds': (8899, [r'D:\SteamLibrary\steamapps\common\SatisfactoryDedicatedServer\FactoryGame\Saved\ModTestKit\token.txt']),
    'client': (8897, [os.path.join(LOCAL, r'FactoryGame\Saved\ModTestKit\token.txt'),
                      r'C:\Program Files (x86)\Steam\steamapps\common\Satisfactory\FactoryGame\Saved\ModTestKit\token.txt']),
}


class KitError(Exception):
    pass


class Kit:
    def __init__(self, target='ds', timeout=120):
        if target in TARGETS:
            port, token_files = TARGETS[target]
            self.url = 'http://127.0.0.1:%d' % port
        else:
            self.url = 'http://' + target
            token_files = []
        self.token_files = token_files
        self.timeout = timeout

    def token(self):
        for path in self.token_files:
            if os.path.isfile(path):
                return open(path, encoding='utf-8').read().strip()
        return os.environ.get('MTK_TOKEN', '')

    def healthy(self):
        try:
            return json.loads(urllib.request.urlopen(self.url + '/health', timeout=5).read()).get('ok', False)
        except Exception:
            return False

    def call(self, cmd, args=None, **kwargs):
        """Runs one command; returns its result dict or raises KitError with the kit's message."""
        body = json.dumps({'cmd': cmd, 'args': dict(args or {}, **kwargs)}).encode()
        req = urllib.request.Request(self.url + '/mtk', data=body, headers={
            'Content-Type': 'application/json', 'Authorization': 'Bearer ' + self.token()})
        try:
            raw = urllib.request.urlopen(req, timeout=self.timeout).read()
        except urllib.error.HTTPError as e:
            raw = e.read()
        except (urllib.error.URLError, ConnectionError) as e:
            raise KitError('%s: kit not reachable at %s (%s)' % (cmd, self.url, getattr(e, 'reason', e)))
        reply = json.loads(raw)
        if not reply.get('ok'):
            raise KitError('%s: %s' % (cmd, reply.get('error')))
        return reply.get('result', {})


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    kit = Kit(argv[1])
    if argv[2] == 'scenario':
        sys.path.insert(0, HERE)
        import scenario
        print(json.dumps(scenario.build(kit, argv[3]), indent=1))
        return 0
    args = json.loads(argv[3]) if len(argv) > 3 else {}
    try:
        print(json.dumps(kit.call(argv[2], args), indent=1))
    except KitError as e:
        print('ERROR', e)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
