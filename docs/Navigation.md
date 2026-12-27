# AI navigation

Characters find their way through a level on a navigation mesh, which covers every floor that they can walk on.
[Recast](https://github.com/recastnavigation/recastnavigation) builds it from the collision of the level, and Detour, which
belongs to it, finds the paths. Levels can be open or closed.

`mapcompiler` writes the mesh next to the level, for example `maps/start.nav_humanoid`. If that file is missing or the level
changed, the engine builds the mesh while loading.

## Sizes of characters

A character needs to know how large it is to find its way, and characters of about the same size share a mesh. The
engine has one size, `humanoid`. The entityDef of a character says which one it uses:

```
entityDef guard {
	"spawnclass"	"Guard"
	"navigation"	"humanoid"
}
```

A size is a decl of the type `navigation`. A project adds more as files in `navigation/`, such as `navigation/large.decl`:

```
navigation large {
	mins			-32 -32 0
	maxs			32 32 128
	maxStepHeight	24
}
```

A project's own `navigation/humanoid.decl` replaces the one of the engine. These are the keys. Those that are left out have
the values of `humanoid`:

| Key | |
| --- | --- |
| `mins`, `maxs` | size of the largest character that uses the mesh |
| `maxStepHeight` | how high a step can be |
| `minFloorCos` | cosine of the steepest slope. `0.7` is about 45 degrees |
| `ledgeDistance` | how close the middle of a character gets to a drop |
| `cellSize` | how exact the mesh is. Smaller values take longer to build |
| `tileSize` | length of the square tiles that the mesh is made of |

A mesh is only built if the level has a character that uses it, or once a script spawns one. A character without
`navigation` walks straight to its goal.

## What the mesh is made of

The mesh covers the meshes, brushes, patches and solid models of the level, and `func_static` entities. Things that move, such as
lifts and crates, aren't in it. Two materials change it without being visible or stopping players:

| Material keyword | |
| --- | --- |
| `navsolid` | AI doesn't walk here |
| `navobstacle` | for the volumes of `func_nav_obstacle` |

`textures/editor/navobstacle` has the second one.

Locked doors close the way, and AI takes another one if there is one. `func_nav_obstacle` does the same for any
other place. Triggering it closes or opens the way, and `start_on 1` closes it from the start.

## Limits

- Characters don't jump, or drop down from ledges higher than `maxStepHeight`.
- Flying characters find their way along the floor below them.
- The mesh doesn't change while the game runs. Prefabs that are disabled when the level starts aren't in it, and if a script
  disables one later, AI still walks around it.
- `func_static` entities that a script removes also stay in it.

## Looking at it

| Console | |
| --- | --- |
| `nav_show 1` | draws the mesh around the player, with closed places in red |
| `nav_show 2` | also draws its borders |
| `nav_type large` | chooses the size for that |
| `navStats` | prints the size of each mesh |
