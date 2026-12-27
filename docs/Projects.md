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

New projects only use scripts. [Cpp.md](./Cpp.md) describes how to add C++ code.

## Making a project

The [launcher](../neo/tools/launcher/README.md) creates, lists and opens projects: `./build.py launcher`, or
`build launcher` on Windows. *Open* shows a project in the [editor](../neo/tools/editor/README.md), and *Play* starts the
game. Without the launcher, copy a folder from `templates/` and change the name in the project file.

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
| `shippingHidden` | commands and CVars that a shipping version hides, see [below](#shipping-versions). Nothing by default |
| `shipping` | `1` in a shipping version. The launcher sets it when it exports one |

Keys that the engine doesn't know are kept, so tools can store their own settings.

### Shipping versions

Players of a finished game have the console too, with everything in it. A project can hide commands and CVars,
for example ones that would spoil a puzzle:

`"shippingHidden"	"noclip notarget g_debug*"`

The names are separated by spaces, and `*` stands for any text. Only versions that the launcher exports for shipping
hide them. Everywhere else they work, and the engine warns about names that don't exist.

- They can't be used in the console, in key bindings, in config files or on the command line, and lists and completion
  don't show them. The engine, the game's code and its GUIs can still use them, so hiding `map` doesn't stop the game
  from changing maps.
- A hidden CVar has the value that `project.cfg` gives it, or its default. The settings menu can still change it, but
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
it the place for default settings and key bindings of the game. A player's config only has the keys that differ from
those, so keys that you add later also reach players who have played before.

## Content

| Folder | |
| --- | --- |
| `def/` | `.def` files with entity definitions |
| `materials/` | `.mtr` files with [materials](./Materials.md) and tables |
| `shaders/materials/` | the project's own [material models](./Materials.md#your-own-models), written in Slang |
| `sound/` | `.sndshd` files with sound shaders, and the sounds |
| `models/` | models and animations, in the glTF format |
| `cameras/` | camera animations, in the glTF format |
| `particles/`, `fx/`, `skins/`, `af/` | particles, effects, skins and articulated figures |
| `decls/` | `.decl` files with decls of the types that scripts add |
| `script/` | scripts |
| `maps/` | [levels](./Levels.md), their prefabs and their scripts |
| `prefabs/` | prefabs that are useful in many places |
| `guis/` | GUIs |
| `strings/` | translated texts |

Definitions can be spread over any number of files and folders. The files that come with the
engine and the sample have one definition per file, in a file with the same name.
[Decls.md](./Decls.md) describes their format.

## Scripts

The rules of a game and its own kinds of entities are written in AngelScript, in `.as` files in `script/` and `maps/`.
[Scripting.md](./Scripting.md) describes how.

A new kind of entity is a script class together with an entity definition that uses it. In the
sample, `def/relay_core.def` and `script/RelayCore.as` make a power core that can be picked up.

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

| Script function | |
| --- | --- |
| `GiveItem( name, count )`, `RemoveItem( name, count )`, `GetItemCount( name )` | the inventory |
| `SetHudParm( name, value )` | sets `gui::name` in the HUD |
| `HudEvent( name )` | runs `onNamedEvent name` in the HUD |
| `GetButtons()`, `GetMove()`, `GetViewAngles()` | what the player is doing |

The HUD also gets `gui::player_health`, `gui::player_maxhealth` and `gui::inventory_<item>`.

## Levels

[Levels.md](./Levels.md) describes the files of a level.

Levels don't have to be closed to run fast. In every frame the engine draws the largest walls into a small depth buffer
on the CPU and skips all models and lights that are completely behind them. Only triangles of at least 256 square units
hide something, and only if their material is opaque and has no `if` in its stages. Doors and other moving models count
too. `r_showOcclusion 1` prints what was in view, what was skipped and how long that took, and `r_useOcclusionCulling 0`
turns it off.

A level can be played right after a change. If it isn't compiled, or its brushes or patches changed since then, the
engine makes a simpler version of it while loading and says so in the console. That version takes longer to draw. All
of the level counts as one area, so doors don't stop sound and the whole level has the same location name. AI navigation
is missing, or still from the last time the level was compiled.

`mapcompiler` compiles levels, which should be done before others play them:

`mapcompiler /path/to/MyGame start`

It's a program for the command line. It comes with the packages, or `./build.py mapcompiler` builds it into
`build/release/`. Several levels can be compiled at once, and `mapcompiler --help` shows the options.

Each of the files below is only made again if something changed that it depends on, and `-force` makes all of them. A
change to one prefab still means going through the whole level.

For `maps/start.level` it writes these files next to it:

| File | |
| --- | --- |
| `start.proc` | geometry and precomputed shadows |
| `start.cm` | collision |
| `start.aas_*` | navigation for AI, only if the level has entities that use it |
| `start.lin` | the way out of the level if it has a leak |

A level has a leak if there is a way from one of its entities to the space outside. It can be played like that, and
`mapcompiler` prints a warning, because doors then don't stop sound and rooms have no location names of their own. For
AI navigation such a level is put
into a box that ends at its sides, with room to walk on top of everything.

The exit code is 0 if all levels were compiled. A missing level or any other error makes it 1.
