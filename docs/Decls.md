# Decls

Decls are the definitions in the text files of a project: entity definitions, [damage](#damage), sounds, skins,
particles, effects, models, articulated figures, [tables](#tables), [materials](./Materials.md),
[environments](./Environments.md), and the types that a game adds in its scripts. They use the same format, except for
materials without a `model`.

Decls are in `.decl` files. The engine finds them in every folder of a project's `content/`, whatever their type is.
[Projects.md](./Projects.md#content) lists the usual folders. Put each decl in a file of its own, with the same name. The
engine also reads files with several decls, also of different types. Names of folders have to be in lower case, because
other ones aren't found on Linux.

## Format

```
particle steam {
	depthHack 0

	stage "cloud" {
		count 20
		material textures/particles/steam
		time 1.5
		size 4 to 16
	}
}
```

- A decl starts with its type and name.
- Each line has a key, and the rest of the line is its value. A value only needs quotes if it has a brace, a comment
  sign or spaces at its ends. Keys can have quotes too.
- A block has a type, usually a name, and its own keys in braces. Blocks can hold more blocks, and their order counts.
- A key that is a list is repeated, with one entry per line.
- Comments start with `//` or stand between `/*` and `*/`.

The console warns with the file and line about keys and blocks that the type doesn't have, and about keys that are
there twice. Entity definitions can have any key, because scripts can read them.

`listFields <type>` lists the keys and blocks of a type, for example `listFields particle` and then
`listFields particle stage` for the keys in its `stage` blocks. The names of types are in the output of `listDecls`.

`listDecls <type>` lists the decls of a type that the level uses, and with `all` behind it every one. `printDecl <type>
<name>` prints one. The Tab key completes the types and names.

`reloadDecls` reads the files that changed, are new or were deleted while the game runs.

The [editor](../neo/tools/editor/README.md#decl-editor) shows the same keys as a form, with their descriptions and defaults.

## Damage

A `damage` decl says what a hit, an explosion or a fall does. The files are in `decls/`, like those of the types of a
game:

```
damage rocket {
	damage 80
	radius 160
	knockback 60

	surface "flesh" {
		sound rocket_flesh
		wound textures/decals/burn1
		wound textures/decals/burn2
	}
}
```

`listFields damage` lists all keys. Those that are left out have their defaults.

- `radius` makes it an explosion. Without one, `RadiusDamage` prints a warning and does nothing.
- A `surface` block has the effects on one type of surface: `none`, `metal`, `stone`, `flesh`, `wood`, `cardboard`,
  `liquid`, `glass`, `plastic` or `ricochet`. The entity that is hit can replace them with keys of its own, such as
  `snd_flesh`.
- In multiplayer games, `rocket_mp` is used instead of `rocket` if there is one.

Entities have it in `def_damage` or `def_splash_damage`, and scripts give its name to `Damage` and `RadiusDamage`. The
engine has these for what it does itself, and a project can replace them with a decl of the same name: `crush`,
`explosion`, `fatalFall`, `generic`, `gib`, `hardFall`, `moverCrush`, `painTrigger`, `softFall`, `suicide` and
`telefrag`.

Scripts can [add fields](./Scripting.md#damage) to all damage decls of a game.

## Tables

A `table` is a curve through points, which turns one number into another one. Materials, particles, GUIs and scripts use
them for things like a flickering light, a fade or the speed of a movement:

```
table lampFlicker {
	type spline
	xMax 2
	point 0 1
	point 0.4 0.2
	point 0.5 0.9
	point 1.7 1
}
```

- `point` has an input and the value there. The points can be at any distance from each other. Two with the same input
  are a jump.
- `type` is what is between them: `linear` has straight lines and is the default, `spline` is a smooth curve that never
  goes higher or lower than the two points beside it, and `step` keeps the value of a point up to the next one.
- `xMin` and `xMax` are the range of the input. Without them, it goes from the first to the last point. If the range is
  wider than the points, the first and the last value stay the same up to its ends.
- The table repeats outside of its range. With `clamp`, it keeps the value at the end of the range instead.
- `yMin` and `yMax` limit the values. There is no limit if `yMax` isn't higher than `yMin`, which is the default.

A material looks up a value with `lampFlicker[ time ]`, and a script with `TableLookup( "lampFlicker", GetTime() )`. The
engine has `sinTable`, `cosTable`, `triangleTable`, `squareTable`, `pulseTable` and `sawToothTable`, which repeat once
for each 1 of the input.

The editor has a [table editor](../neo/tools/editor/README.md#table-editor) that shows the curve.

## Types of a game

A script class that inherits from `idDecl` is a new type. [Scripting.md](./Scripting.md#decl-types) describes how to
make one. Its decls usually go into `decls/`. [C++ code](./Cpp.md#decl-types) can add types too.

## Old files

Each type had its own extension before, like `.mtr` for materials and `.def` for entity definitions. The engine doesn't
load these files anymore, and the console warns if a project still has some. This renames them, and adds the type to decls
that don't have one:

```
python3 utils/rename_decls.py path/to/project
```
