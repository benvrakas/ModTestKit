# Scenarios and the bench

## Scenarios

A scenario is a Python file `Scenarios/<Mod>/<name>.py`:

```python
DESCRIPTION = 'one line'
ORIGIN = (0, 0, 1500)     # metres; built in the air, no terrain needed
SECONDS = 300             # how long to watch

def build(kit, origin): ...        # build the world; return anything check() needs
def sample(kit): ...               # one observation, taken every 5 s (optional)
def check(built, samples): ...     # list of failures, [] = pass (optional)
```

`Tools/mtk/scenario.py run <Mod>/<name> [x,y,z] [--on ds|client] [--seconds N]` builds it, watches it, checks it and
writes the report to `D:\SFMod\TestEnv\reports\<Mod>\` (`MTK_REPORTS` changes the folder). `scenario.py list` shows
them; `scenario.py build` only builds.

Rules that keep scenarios comparable with real saves:

- Factories are frozen, as on the bench. Build stand-ins (a machine with its recipe, belts, storage) only where a mod
  reads the factory, give them their ingredients and let them run until their productivity is measured (about 90 s),
  then `freeze`: frozen machines keep their last productivity, as a real save's machines do. The kit's `flow` then
  moves the items into and out of platforms.
- Build on the dedicated server with only the mods under test (`dev.py mods <Mod> ...`): mods that hook holograms
  can crash building without a player (InfiniteZoop does).
- One world per run: `dev.py world` starts a new creative world (no power, no build cost, all unlocked).

Train scenarios (`Scenarios/Trains`) share `_common.py`: an observation of every train and the usual failures
(self-driving errors, standing undocked for 2 minutes, too few dockings).

## Bench

`Tools/mtk/bench.py` runs a copy of a real save at train-network cost:

1. `bench.py record <save> [minutes]`: the full save runs normally; every freight and fluid platform's flow to and from
   its belts and pipes is measured while no train is docked and it isn't full (loading) or empty (unloading). The
   rates are written next to the save as `<save>.rates.json`.
2. `bench.py run <save> [minutes]`: the save loads, everything but train stations and platforms is frozen, and each
   platform is filled or drained at its recorded rate. Trains and server frame time are sampled every 15 s.
3. `bench.py perf <save>`: frame time unfrozen, then frozen.

The save needs its own mods on the server.

## Workspace tools (D:\SFMod)

`Tools/mtk/dev.py` is the development loop of the kit itself: `release`, `install` (SBM onto the D: server),
`world [save]`, `cycle`, and `mods <keep...>` / `mods restore` (parks the server's other mods in `Mods.parked`).
