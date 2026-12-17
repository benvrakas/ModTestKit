# Mod Test Kit

A test-only Satisfactory mod for mod developers. It opens a local control endpoint in the game or a dedicated server,
so scripts can build test worlds, drive the game, take screenshots and observe it. Not for normal play, and not on the
Satisfactory Mod Repository.

- **Control endpoint:** `POST http://127.0.0.1:<port>/mtk` with `{"cmd": "...", "args": {...}}` and
  `Authorization: Bearer <token>`. Port 8897 in the game, 8899 on a dedicated server (`-MTKPort=` changes it). The
  token is written to `FactoryGame/Saved/ModTestKit/token.txt` on first start. It only listens on 127.0.0.1.
- **Python client:** `Tools/mtk/mtk.py <ds|client> <command> [json]`, or `Kit('ds').call(...)` in a script.
- **Commands** (`help` lists them with their arguments):
  - Any mod, through reflection: `find`, `props`, `set`, `call` (UFUNCTIONs), `exec` (console), `chat` (SML chat
    commands, e.g. `/st monitor`), `destroy`, `components`, `recipes`, `trace`.
  - Building: `build` (any recipe, through the game's own hologram), `belt`, `pipe` (untested), `connections`.
  - Items: `inv` (list, add, clear any inventory).
  - Bench: `freeze` (stops every building's factory tick and pipe flow, train stations and platforms excepted),
    `flow` (fills or drains a platform or any building at a rate on game time), `platform_rates` (records what each
    platform takes from or gives to its belts), `perf` (frame time).
  - Trains: `track`, `track_holo`, `track_ends`, `vehicle`, `stations`, `trains`, `train_set`, `platform`,
    `rail_path` (the game's path search to a station, with each vehicle's track position), `rail_fix`.
  - Client (needs a local player): `view` (camera), `ui_open` / `ui_click` (a tab or button by its label) / `ui_chat` (a chat command as the player) / `ui_close` / `ui_list` (menus), `screenshot`,
    `load_save`.
- **Your own commands:** a test mod adds commands with the `MTK_COMMAND` macro or `FMTKCommands::Get().Register(...)`
  (`Source/ModTestKit/Public/MTKCommands.h`).
- **Scenarios:** Python files under `Scenarios/<Mod>/` that build a small world, watch it and check it;
  `Tools/mtk/scenario.py run <Mod>/<name>` writes a pass/fail report. See `Docs/Scenarios.md`.
- **Bench on a real save:** `Tools/mtk/bench.py` records each platform's rates on a copy of a save, then runs it frozen
  with the platforms fed and drained at those rates, so a big factory runs at train-network cost only.
- **Python helpers:** `rail.py` (track shapes, stations with platforms, trains), `factory.py` (buildings, belts,
  stand-in factories).

Units: metres and degrees in every command and script.

The hologram build approach follows [Satisfactory MCP](https://github.com/ksooad/satisfactory-mcp) (MIT) by ksooad:
spawn a hologram from a recipe without a player, let it tick until it may be built, then construct it.

AI usage: this mod was written by an AI coding assistant (Anthropic's Claude), directed and tested by the author.
