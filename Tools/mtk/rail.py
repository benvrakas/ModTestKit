"""Rail world-building helpers on top of the kit: stations with platform chains, track shapes, trains.

All positions are metres, directions are unit vectors in the XY plane (or with a grade), angles are degrees.
A track end is a dict {'at': (x, y, z), 'dir': (dx, dy, dz)} where dir points out of the track, away from it.
"""
import math

STATION_LEN = 16.0  # a station and each platform are 16 m long
PLATFORM_RECIPES = {
    'freight': 'Recipe_TrainDockingStation_C',
    'fluid': 'Recipe_TrainDockingStationLiquid_C',
    'empty': 'Recipe_TrainPlatformEmpty_C',
}
CAR_RECIPES = {'loco': 'Recipe_Locomotive_C', 'freight': 'Recipe_FreightWagon_C', 'fluid': 'Recipe_FreightWagon_C'}
# A car name ending in '_r' (e.g. 'loco_r') faces backwards: the rear locomotive of a push-pull train.
CAR_LEN = 16.0


def add(a, b, s=1.0):
    return tuple(a[i] + b[i] * s for i in range(3))


def sub(a, b):
    return tuple(a[i] - b[i] for i in range(3))


def norm(v):
    n = math.sqrt(sum(c * c for c in v)) or 1.0
    return tuple(c / n for c in v)


def heading(yaw):
    r = math.radians(yaw)
    return (math.cos(r), math.sin(r), 0.0)


class Rail:
    def __init__(self, kit):
        self.kit = kit

    # ----- track -----
    def track(self, points, tangents=None):
        args = {'points': [list(p) for p in points]}
        if tangents:
            args['tangents'] = [list(t) for t in tangents]
        return self.kit.call('track', args)

    def line(self, start, end, pieces=1):
        """Straight track from start to end in equal pieces (the game's pieces are at most about 100 m)."""
        for i in range(pieces):
            a = add(start, sub(end, start), i / pieces)
            b = add(start, sub(end, start), (i + 1) / pieces)
            self.track([a, b])
        return {'at': end, 'dir': norm(sub(end, start))}

    def arc(self, center, radius, a0, a1, z, pieces=None):
        """Circular arc around center from angle a0 to a1 (degrees, counter-clockwise if a1 > a0)."""
        sweep = a1 - a0
        pieces = pieces or max(1, int(math.ceil(abs(sweep) / 30.0)))
        k = 4.0 / 3.0 * math.tan(math.radians(abs(sweep) / pieces) / 4.0) * radius  # cubic Bezier handle length
        sign = 1 if sweep > 0 else -1
        for i in range(pieces):
            p = []
            t = []
            for a in (a0 + sweep * i / pieces, a0 + sweep * (i + 1) / pieces):
                r = math.radians(a)
                p.append((center[0] + radius * math.cos(r), center[1] + radius * math.sin(r), z))
                # Unreal tangents are 3x the Bezier handle.
                t.append((-math.sin(r) * sign * 3 * k, math.cos(r) * sign * 3 * k, 0.0))
            self.track(p, t)
        r = math.radians(a1)
        return {'at': (center[0] + radius * math.cos(r), center[1] + radius * math.sin(r), z),
                'dir': (-math.sin(r) * sign, math.cos(r) * sign, 0.0)}

    def connect(self, a, b, pieces=1):
        """Smooth track from end a to end b (each end's dir points away from its own track)."""
        dist = math.dist(a['at'], b['at'])
        ta = tuple(c * dist for c in a['dir'])
        tb = tuple(-c * dist for c in b['dir'])
        if pieces == 1:
            return self.track([a['at'], b['at']], [ta, tb])
        # Split the Hermite curve into pieces at equal parameter steps.
        def point(s):
            h00, h10, h01, h11 = 2 * s ** 3 - 3 * s ** 2 + 1, s ** 3 - 2 * s ** 2 + s, -2 * s ** 3 + 3 * s ** 2, s ** 3 - s ** 2
            return tuple(h00 * a['at'][i] + h10 * ta[i] + h01 * b['at'][i] + h11 * tb[i] for i in range(3))

        def deriv(s):
            d00, d10, d01, d11 = 6 * s ** 2 - 6 * s, 3 * s ** 2 - 4 * s + 1, -6 * s ** 2 + 6 * s, 3 * s ** 2 - 2 * s
            return tuple((d00 * a['at'][i] + d10 * ta[i] + d01 * b['at'][i] + d11 * tb[i]) / pieces for i in range(3))
        for i in range(pieces):
            s0, s1 = i / pieces, (i + 1) / pieces
            self.track([point(s0), point(s1)], [deriv(s0), deriv(s1)])

    def ends(self, near=None, radius=100):
        args = {'free_only': True}
        if near:
            args.update(near=list(near), radius=radius)
        return [{'at': tuple(e['at']), 'dir': tuple(e['dir']), 'track': e['track']} for e in self.kit.call('track_ends', args)['ends']]

    # ----- stations -----
    def station(self, name, center, yaw, platforms=(), force=True):
        """Station centred at center facing yaw, with platforms chained on its +yaw side.

        Returns {'id', 'platforms': [ids], 'front': end beyond the last platform, 'back': end behind the station}.
        """
        d = heading(yaw)
        built = self.kit.call('build', recipe='Recipe_TrainStation_C', at=list(center), yaw=yaw, force=force)['built']
        self.kit.call('stations', rename={built['id']: name})
        prev, ids = built['id'], []
        for i, kind in enumerate(platforms):
            at = add(center, d, STATION_LEN * (i + 1))
            p = self.kit.call('build', recipe=PLATFORM_RECIPES[kind], at=list(at), snap_to=prev,
                              snap_at=list(add(center, d, STATION_LEN * (i + 0.5))), force=force)['built']
            ids.append(p['id'])
            prev = p['id']
        front = {'at': add(center, d, STATION_LEN * (len(platforms) + 0.5)), 'dir': d}
        back = {'at': add(center, d, -STATION_LEN * 0.5), 'dir': tuple(-c for c in d)}
        return {'id': built['id'], 'name': name, 'platforms': ids, 'front': front, 'back': back}

    # ----- trains -----
    def train(self, name, at, yaw, cars, stops=(), self_driving=True, reverse=False):
        """Places a consist (e.g. ['loco', 'freight', 'loco_r']) with its first car at `at` facing yaw, the rest behind it."""
        d = heading(yaw)
        first = None
        for i, car in enumerate(cars):
            backwards = reverse != car.endswith('_r')
            r = self.kit.call('vehicle', recipe=CAR_RECIPES[car.replace('_r', '')], at=list(add(at, d, -CAR_LEN * i)),
                              yaw=(yaw + 180) % 360 if backwards else yaw)
            first = first or r['built']['id']
        args = {'train': first, 'name': name, 'self_driving': self_driving}
        if stops:
            args['stops'] = list(stops)
        return self.kit.call('train_set', args)
