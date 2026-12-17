# Changelog

## 0.1.26

- ui_chat sends a chat command as the local player (opens windows like /at monitor); shots take a chat field.

## 0.1.25

- ui_click moves the pointer onto the label before clicking (buttons click only while hovered).

## 0.1.24

- ui_click clicks a shown label with a real mouse click through Slate (hit-tested first).

## 0.1.23

- ui_click clicks only a button that holds the label (no longer the first button nearby).

## 0.1.22

- ui_click: clicks the button around a shown label (a menu tab); shots.py plans take a tab per shot.

## 0.1.21

- freeze also stops frozen buildings' actor and component ticks (animations, mod logic); bench loads saves by name.

## 0.1.20

- platform_rates: records each platform's belt and pipe rates while no train is docked; perf: server frame time; bench.py record/run/perf for real saves.

## 0.1.19

- freeze hooks every Factory_Tick implementation of the game's buildings (build fix).

## 0.1.18

- freeze hooks every Factory_Tick implementation of the game's buildings; train stations and platforms keep ticking as in vanilla.

## 0.1.17

- freeze stops each building's own factory tick (vanilla docking keeps working); call again to include buildings built later.

## 0.1.16

- freeze switches off the buildable subsystem's factory tick (and pipe flow); the kit ticks train stations and platforms itself.

## 0.1.15

- freeze: stops every building's factory tick and pipe flow except train stations and platforms (or given classes); flow: fills or drains a platform at a rate on game time.

## 0.1.14

- inv add fills the biggest inventory first; belts keep their links (linked after spawning, then re-added to the conveyor tick groups).

## 0.1.13

- Factory commands: connections, belt, pipe, inv (list/add/clear items), chat (runs chat commands as the console), platform (load/unload mode).

## 0.1.12

- Client commands: view (camera), ui_open / ui_close / ui_list (menus), screenshot, load_save; vehicle flip by turning the placed hologram.

## 0.1.11

- vehicle {reverse}: reliable flip (diagnostic fields trackDirection/turnedHologram).

## 0.1.10

- Buildings placed at a yaw build their integrated parts (station track) at that yaw too (trains found turned stations unreachable); vehicle {reverse}/{yaw} flips the vehicle.

## 0.1.9

- rail_path command: each vehicle's track position and the game's own path search to a station; dev.py mods parks other server mods.

## 0.1.8

- build {trace} aims down onto the floor like a player's build gun; trace command.

## 0.1.7

- The first locomotive placed on a train becomes its multiple-unit master, as for a player (self-driving trains found no station without one); train_set master; vehicle flips reliably.

## 0.1.6

- track_holo builds track the way a player does (snap, click, aim, click); vehicle faces a given yaw.

## 0.1.5

- Recipe lookup prefers the game's own class when mods carry a copy of the same name, and takes asset paths; track uses the game's track recipe by path.

## 0.1.4

- track joins mark the track graphs for a full rebuild (trains could not path over joined track); rail_fix command.

## 0.1.3

- Builds through soft warnings and the hologram's first-frames initializing flag, as the build gun does; rail.py world-building helpers.

## 0.1.2

- components and track_ends commands (positions and directions of components and open track ends).

## 0.1.1

- Builds on a dedicated server without players (default construction id); client reports an unreachable kit plainly; dev.py release/install/world loop.

## 0.1.0

- First version: local control endpoint (client port 8897, dedicated server 8899, token in
  `FactoryGame/Saved/ModTestKit/token.txt`), generic commands (help, ping, exec, find, props, set, call, destroy,
  recipes), building (any buildable by recipe through the game's hologram, exact track splines with turnout levers,
  rail vehicles), trains (stations, trains, train_set).
