# Projects

A project is a folder that holds everything that belongs to one game. The engine itself has no
game in it, it runs whichever project it is given.

```
MyGame/
	MyGame.idproject	the project file
	content/			maps, definitions, scripts, materials, sounds, GUIs, ...
	binaries/			game library, only for projects with C++ code
	source/				source of that library, only for projects with C++ code
```

## Making a project

The [launcher](../neo/tools/launcher/README.md) creates, lists and opens projects: `./build.py launcher`, or
`build launcher` on Windows. Without it, copy a folder from `templates/` and change the name in the project file.

## Running a project

`dhewm3 +set fs_project /path/to/MyGame`

The path can be the folder or the project file. On macOS it has to be a full path, because the
engine changes its working directory when it starts. Without `fs_project` the engine uses a project
file next to the executable, so a finished game can ship as one folder:

```
dhewm3, game library, ...
base/					content of the engine
MyGame.idproject
content/
```

On macOS all of that is inside the app: the game library in `Contents/Frameworks/`, the rest in `Contents/Resources/`.
The [launcher](../neo/tools/launcher/README.md#exporting-a-game) makes these folders with *Export*.

## The project file

```
project 1 {
	"name"			"My Game"
	"startMap"		"start"
}
```

The number is the version of the format.

| Key | |
| --- | --- |
| `name` | title of the game, the only key that is required |
| `folder` | name of the folder for savegames, configs and screenshots. Made from the name if it isn't set |
| `startMap` | map that a new game starts on, relative to `content/maps` |
| `mainMenu` | GUI to use as main menu. Without one the game goes straight to the start map, and Escape opens the menu that comes with the engine |
| `gameLibrary` | name of the library in `binaries/`, without extension. Projects without one use the library that comes with the engine |
| `shippingExclude` | commands and CVars that a shipping version leaves out, see [below](#shipping-versions). Nothing by default |
| `shipping` | `1` in a shipping version. The launcher sets it when it exports one |

Keys that the engine doesn't know are kept, so tools can store their own settings.

### Shipping versions

Players of a finished game have the console too, with everything in it. A project can leave out commands and CVars,
for example ones that would spoil a puzzle:

`"shippingExclude"	"noclip notarget g_debug*"`

The names are separated by spaces, and `*` stands for any text. Only versions that the launcher exports for shipping
leave them out. Everywhere else they work, and the engine warns about names that don't exist.

- They can't be used in the console, in key bindings, in config files or on the command line, and lists and completion
  don't show them. The engine, the game's code and its GUIs can still use them, so excluding `map` doesn't stop the game
  from changing maps.
- An excluded CVar has the value that `project.cfg` gives it, or its default. The settings menu can still change it, but
  the change isn't saved.
- This isn't a protection. The project file is plain text next to the game, so players can remove the line.

## Where files come from

The engine looks for a file in these places, in this order:

1. the save folder of the project, for example `~/.local/share/dhewm3/my_game` on Linux
2. `content/` of the project
3. `base/` of the engine

A project replaces a file of the engine by having one with the same path. Files that the tools
write, like compiled maps, go to `content/`. Savegames, configs and screenshots go to the save
folder. If there is a `content/project.cfg` it runs after the engine's `default.cfg`, which makes
it the place for default settings and key bindings of the game.

## Content

| Folder | |
| --- | --- |
| `def/` | `.def` files with entity definitions |
| `materials/` | `.mtr` files with materials and tables |
| `sound/` | `.sndshd` files with sound shaders, and the sounds |
| `models/` | models and animations, in the glTF format |
| `cameras/` | camera animations, in the glTF format |
| `particles/`, `fx/`, `skins/`, `af/` | particles, effects, skins and articulated figures |
| `script/` | scripts, starting with `main.script` |
| `maps/` | maps, each with an optional script of the same name |
| `guis/` | GUIs |
| `strings/` | translated texts |

Definitions can be spread over any number of files and folders. The files that come with the
engine and the sample have one definition per file, in a file with the same name.

## Scripts

`script/main.script` is compiled at startup and includes the other scripts of the project. It has
to have a `game_main` function. `script/engine.script` has the script objects of the framework.

When a map starts, the `main` function in `maps/<name>.script` runs.

Every event of the C++ code can be called from scripts without declaring it first.
The `const idEventDef` lines in `neo/game/` show which ones there are.

A new kind of entity is a script object together with an entity definition that uses it. In the
sample, `def/relay_core.def` and `script/core.script` make a power core that can be picked up.

### The player

The player of the framework walks, jumps, crouches, swims and climbs, and has health and an
inventory. It has no weapons and knows nothing about the items it carries, they are only names
with a number. A project changes the player with its own `def/player.def` that inherits
`player_base`:

```
entityDef player {
	"inherit"		"player_base"
	"hud"			"guis/hud.gui"
}
```

| Script event | |
| --- | --- |
| `giveItem( name, count )`, `removeItem( name, count )`, `getItemCount( name )` | the inventory |
| `setHudParm( name, value )` | sets `gui::name` in the HUD |
| `hudEvent( name )` | runs `onNamedEvent name` in the HUD |
| `getButtons()`, `getMove()`, `getViewAngles()` | what the player is doing |

The HUD also gets `gui::player_health`, `gui::player_maxhealth` and `gui::inventory_<item>`.

## Maps

`dmap` compiles a map, which has to be done after every change to the geometry or lights:

`dhewm3 +set fs_project /path/to/MyGame +dmap start +quit`
