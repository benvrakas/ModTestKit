"""Factory helpers on top of the kit: buildings, belts between named connections, and small feeds and drains for
platforms (or any building with belt connections), so stations get real supply and demand.

Positions are metres. A connection reference is "<actor id>.<connection name>" (see the kit's connections command).
"""
from rail import add

CONTAINER = 'Recipe_StorageContainerMk1_C'
CONSTRUCTOR = 'Recipe_ConstructorMk1_C'


class Factory:
    def __init__(self, kit):
        self.kit = kit

    def build(self, recipe, at, yaw=0.0):
        return self.kit.call('build', recipe=recipe, at=list(at), yaw=yaw, force=True)['built']['id']

    def connections(self, actor, kind='belt'):
        return {c['name']: c for c in self.kit.call('connections', id=actor)['connections'] if c['kind'] == kind}

    def free(self, actor, direction):
        """The first unconnected belt connection of actor going {direction} ('input' or 'output'), as a reference."""
        for name, c in sorted(self.connections(actor).items()):
            if c['direction'] == direction and not c['to']:
                return '%s.%s' % (actor, name), c
        raise ValueError('%s has no free %s' % (actor, direction))

    def belt(self, src, dst, recipe=None):
        args = {'from': src, 'to': dst}
        if recipe:
            args['recipe'] = recipe
        return self.kit.call('belt', args)['built']['id']

    def machine(self, building, recipe, at, yaw=0.0):
        m = self.build(building, at, yaw)
        self.kit.call('call', id=m, function='SetRecipe', params={'recipe': recipe})
        return m

    def feed(self, target, product_recipe, ingredient, count=2400, distance=15.0, target_input=None):
        """Container (filled with ingredient) -> constructor making product_recipe -> target's free input.

        Built outward from the target's input. Returns {'container', 'machine'}; top_up() refills the container.
        """
        ref, c = (target_input, None) if target_input else self.free(target, 'input')
        if c is None:
            c = self.connections(ref.rsplit('.', 1)[0])[ref.rsplit('.', 1)[1]]
        out = tuple(d / 100.0 for d in c['dir'])  # connection normals come back scaled to 1 m
        m = self.machine(CONSTRUCTOR, product_recipe, add(c['at'], out, distance))
        box = self.build(CONTAINER, add(c['at'], out, distance * 2))
        self.belt(self.free(m, 'output')[0], ref)
        self.belt(self.free(box, 'output')[0], self.free(m, 'input')[0])
        self.top_up(box, ingredient, count)
        return {'container': box, 'machine': m}

    def drain(self, source, distance=15.0, source_output=None):
        """source's free output -> belt -> storage container. Returns the container; empty() clears it."""
        ref, c = (source_output, None) if source_output else self.free(source, 'output')
        if c is None:
            c = self.connections(ref.rsplit('.', 1)[0])[ref.rsplit('.', 1)[1]]
        out = tuple(d / 100.0 for d in c['dir'])
        box = self.build(CONTAINER, add(c['at'], out, distance))
        self.belt(ref, self.free(box, 'input')[0])
        return box

    def top_up(self, container, item, count=2400):
        self.kit.call('inv', id=container, clear=True, add=[[item, count]])

    def empty(self, container):
        self.kit.call('inv', id=container, clear=True)

    def items(self, actor):
        totals = {}
        for inv in self.kit.call('inv', id=actor)['inventories']:
            for k, v in inv['items'].items():
                totals[k] = totals.get(k, 0) + v
        return totals
