# Mod Test Kit

A test-only Satisfactory mod for mod developers. It opens a local control endpoint in the game or a dedicated server,
so scripts can build test worlds, drive the game and observe it. Not for normal play, and not on the Satisfactory Mod
Repository.

- **Control endpoint:** `POST http://127.0.0.1:<port>/mtk` with `{"cmd": "...", "args": {...}}` and
  `Authorization: Bearer <token>`. Port 8897 in the game, 8899 on a dedicated server (`-MTKPort=` changes it). The
  token is written to `FactoryGame/Saved/ModTestKit/token.txt` on first start. It only listens on 127.0.0.1.
- **Client:** `Tools/mtk/mtk.py <ds|client> <command> [json]`, or `Kit('ds').call(...)` from Python.
- **Commands:** `help` lists them. Generic ones work with any mod through reflection: `find`, `props`, `set`, `call`,
  `exec` (console commands), `destroy`. Building: `build` (any recipe, through the game's own hologram), `track`
  (exact spline track, turnouts get levers), `vehicle`. Trains: `stations`, `trains`, `train_set`.
- **Your own commands:** a test mod can add commands with `FMTKCommands::Get().Register(...)` or the `MTK_COMMAND`
  macro (`Source/ModTestKit/Public/MTKCommands.h`).
- **Scenarios:** JSON files that describe a test world; `Docs/Scenarios.md`. Train scenarios live in
  `Scenarios/Trains`.

Units: metres and degrees everywhere in commands and scenarios.

The hologram build approach follows [Satisfactory MCP](https://github.com/ksooad/satisfactory-mcp) (MIT) by ksooad:
spawn a hologram from a recipe without a player, let it tick until it may be built, then construct it.

AI usage: this mod was written by an AI coding assistant (Anthropic's Claude), directed and tested by the author.
