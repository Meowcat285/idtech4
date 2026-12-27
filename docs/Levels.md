# Levels

A level is made of a level file and its sections:

| File | |
| --- | --- |
| `maps/start.level` | the settings of the level and a list of its sections |
| `maps/start/hall.section` | the brushes, patches and entities of the section `hall` |

People can work on different sections of a level at the same time, because each one is a file of its own.
How a level is split up is up to you. A small one can have a single section.

Both are text files in the format of [decls](./Decls.md). [Relay](../samples/relay/content/maps/relay.level) has
a level with three sections. After a change the level has to be [compiled](./Projects.md#levels).

## Level files

```
level {
	version	1
	settings {
		spawnclass	RelayMap
	}
	section start {
		id	ea2b2676c28c0db2
	}
	section hall {
		id	fab06702d8b59841
	}
}
```

`settings` has the keys of the entity `worldspawn`. The class of the level's script is one of them.

A section can have these keys:

| Key | |
| --- | --- |
| `id` | see [Ids](#ids) |
| `origin` | moves everything in the section, `0 0 0` if it's missing |
| `level` | puts another level here, such as `maps/house`. The section then has no file of its own |
| `load` | `always` or `script`. Sections with `script` are meant to be loaded by the game's scripts when it needs them. That isn't possible yet, so they are loaded together with the level |

## Levels inside levels

A level can contain other levels, and the same one more than once:

```
	section house1 {
		id		a0c5d1f2b3e49786
		level	maps/house
		origin	1024 0 0
	}
	section house2 {
		id		b7e2094c5d1a8f36
		level	maps/house
		origin	2048 0 0
	}
```

The names of their entities get the name of the section in front, so the entity `door` of the first house is
`house1/door`. Use that name to refer to it from the outside. Inside `maps/house` it's still `door`: keys of its
entities whose value is the name of an entity in the same level are changed along with it.

Only the settings of the level that is started are used. Saving it doesn't change the levels inside it.

Every entity needs a name that is unique in its level. If two sections use the same one, there is a warning
and the second entity gets the name of its section in front.

## Sections

```
section hall {
	version	1
	brush {
		id	e6696dce9c3abedb
		side	1 0 0 -400 0.0078125 0 0 0 0.0078125 0 textures/relay/wall
	}
	patch {
		id	c1f2e3d4a5b69788
		material	textures/relay/wall
		size	3 3
		vertex	0 0 64 0 0
	}
	entity gate {
		id	d50cda17e6b2f394
		classname	func_door
		movedir	-1
		brush {
		}
	}
}
```

The brush and the patch are shortened here. A brush needs at least four sides, and a patch as many vertices as its size says.

| Block | |
| --- | --- |
| `brush` | each `side` has a plane (its normal, which points out of the brush, and its distance), the six numbers of the texture matrix, and a material |
| `patch` | a curved surface: `material`, `size` with its width and height, each `vertex` with its position and texture coordinates, and optionally `subdivisions` |
| `entity` | its keys, and brushes and patches if it has any. Those outside of an entity belong to the world |

## Ids

Sections, brushes, patches and entities have an id that never changes, so tools can recognize them after they were
renamed or moved. Entities refer to each other by name.

If you write a level by hand, leave the ids out. Everything without one, or with one that something else in the
level already has, gets a new one when the level is saved.

## Old maps

The engine doesn't load `.map` files. `mapcompiler` turns the ones of _Doom 3_ editors such as DarkRadiant into levels:

`mapcompiler -import /path/to/old.map /path/to/MyGame start`

This makes `maps/start.level` with one section, `main`. It doesn't replace a level that already exists.
Only the map is converted. The project needs its own materials, models and entity definitions.
