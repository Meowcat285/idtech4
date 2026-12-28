# Levels

A level is a list of prefabs. A prefab is a file with meshes, volumes, models and entities, and it can contain
other prefabs:

| File | |
| --- | --- |
| `maps/start.level` | the settings of the level and its prefabs |
| `maps/start/hall.prefab` | a part of this level |
| `prefabs/street_lamp.prefab` | something that is useful in many places |

Prefabs that are made for one level go into the folder with its name, and the others into `prefabs/`. They work the
same way, and any prefab can be placed in any level.

People can work on different parts of a level at the same time, because each one is a file of its own.
How a level is split up is up to you. A small one can have a single prefab.

All of them are text files in the format of [decls](./Decls.md). [Relay](../samples/relay/content/maps/relay.level)
has a prefab for each of its three rooms, and they use other prefabs for lamps and power cores. A changed level
can be played right away, and [compiling](./Projects.md#levels) it makes it load faster.

## Level files

```
level {
	version	1
	settings {
		spawnclass	RelayMap
	}
	prefab start {
		id		ea2b2676c28c0db2
		source	maps/relay/start
	}
	prefab hall {
		id		fab06702d8b59841
		source	maps/relay/hall
	}
}
```

`settings` has the keys of the entity `worldspawn`. The class of the level's script is one of them. The rest of the
file can have the same blocks as a prefab.

## Prefab files

```
prefab hall {
	version	1
	mesh {
		id	e6696dce9c3abedb
	}
	entity gate {
		id	d50cda17e6b2f394
		classname	func_door
		movedir	-1
		mesh {
		}
	}
}
```

The meshes are shortened here.

| Block | |
| --- | --- |
| `mesh` | anything that can be seen, made of polygons, see [Meshes](#meshes) |
| `volume` | the shape of something that isn't drawn, such as a trigger, see [Volumes](#volumes) |
| `entity` | its keys, and meshes and volumes if it has any. Those outside of an entity belong to the world |
| `model` | a model without an entity, see [Placed models](#placed-models) |
| `prefab` | another prefab, see below |

### Meshes

```
mesh {
	id	e6696dce9c3abedb
	origin	256 0 0
	material	1 textures/relay/wall
	material	2 textures/relay/floor
	vertex	1 0 0 0
	vertex	2 128 0 0
	vertex	3 128 0 128
	vertex	4 0 0 128
	face	1 1 0.0078125 0 0 0 0 0 -0.0078125 0 1 2 3 4
}
```

| Key | |
| --- | --- |
| `origin`, `rotation` | where the mesh is. The rotation is a matrix with nine numbers |
| `collision` | `auto`, `mesh`, `hull` or `none` |
| `material` | a number, and the material |
| `vertex` | a number, and the position relative to the origin |
| `face` | a number, the number of the material, two texture axes with four numbers each, and the numbers of at least three vertices |
| `uv` | the number of a face, and two texture coordinates for each of its corners |
| `color` | the number of a face, and a color like `ff8000ff` for each of its corners |
| `soft` | two vertices. The faces on both sides of this edge are shaded as one smooth surface |
| `shape` | a block with the settings that the map editor made the mesh from. The game ignores it |

The vertices of a face are in counter-clockwise order when looking at its front. A face can be concave, but it can't have
a hole. For an opening, go from the outer edge to the inner one and back, so that two vertices are in the list twice.
A texture coordinate is the position of a vertex times the first three numbers of an axis, plus the fourth. A face with
the word `uv` instead of the axes has a line `uv`.

The numbers only need to be different from each other. They stay the same when the mesh is changed.

With `auto` collision, a mesh that is closed and convex is solid. Anything else collides with its faces and has no inside,
so something small and fast could end up behind them. That's also what `mesh` does. `hull` makes the mesh solid with the
smallest convex shape around it. It can have up to 256 vertices. Things that move freely, like crates, have to be solid.

### Volumes

```
volume {
	material	textures/common/trigger
	side	1 0 0 -64
	side	-1 0 0 -64
	side	0 1 0 -64
	side	0 -1 0 -64
	side	0 0 1 -128
	side	0 0 -1 0
}
```

A volume is a convex shape with one material, and it isn't drawn. Each side has its normal, which points outwards, and
its distance. Water that players can see needs a mesh.

## Placing prefabs

This is how a prefab is placed in a level, or in another prefab:

```
prefab lamp_12 {
	source	prefabs/street_lamp
	origin	512 -128 0
	angle	90
	override bulb {
		_color	1 0.8 0.6
	}
}
```

| Key | |
| --- | --- |
| `id` | see [Ids](#ids) |
| `source` | the file. It can also be a whole level, such as `maps/house.level`, whose settings are left out then |
| `origin` | its position |
| `angle` or `rotation` | turns it around the vertical axis, or in any direction with a 3x3 matrix |
| `enabled` | `1` if scripts can disable it, or `0` if it also isn't there when the level starts. See [Enabling and disabling](#enabling-and-disabling) |
| `load` | `always` or `script`. Prefabs with `script` can be disabled as well. They are meant to be loaded by the game's scripts when it needs them. That isn't possible yet, so they are loaded together with the level |

An `override` changes keys of one entity or model in this copy. For something in a prefab inside the prefab, its name
is like `post/bulb`. A change to the file of a prefab changes all of its copies, except for keys with an override.

### Names

The names of entities get the name of the prefab in front. The light in the example is `lamp_12/bulb`, and if that lamp
is in the prefab `hall`, it is `hall/lamp_12/bulb`. Scripts use this full name.

A key of an entity can refer to other entities by their name in the same prefab, so in the file of the lamp it's
still `bulb`. If there is none with that name, it's looked up in the prefab around it, and at last in the level.
An entity in the prefab `start` can have `hall/gate` as its target, for example.

### Enabling and disabling

Scripts can switch the prefabs that have the key `enabled` where they are placed, with `0` or `1`:

```
SetPrefabEnabled( "hall/night_lights", true );
SetPrefabEnabled( "*/night_lights", true );		// in all prefabs that have one
if ( IsPrefabEnabled( "hall" ) ) {
```

What is in a prefab is only there while the prefab and those around it are enabled. The change happens at the start of
the next frame. In multiplayer the server decides.

The entities of a disabled prefab are removed. When it's enabled again, they start from the beginning, except for
those that the game had removed itself, such as an item that was picked up.

The other prefabs become a part of the level or of the switchable prefab around them, and their meshes are drawn together
with those next to them. Disabling one of those does nothing except for a warning in the console. The meshes of a switchable
prefab become an entity with the name `<prefab>/geometry`. Sound volumes and their openings stay when
their prefab is disabled.

`listPrefabs` shows all prefabs in the console, and `enablePrefab <name>` and `disablePrefab <name>` switch them.
Put a name with `*` in quotes there.

### Saving from the game

Commands such as `saveLights` write changes to the files of the prefabs. If a prefab is in the level more than once,
its file isn't changed and there is a warning. New entities are added to the `.level` file.

## Placed models

```
model crate_1 {
	model	models/crate.gltf
	origin	-300 380 0
	angle	15
}
```

Use this for models that only stand there. They don't count towards the limit of 4096 entities, and scripts can't
change them. The name is optional.

| Key | |
| --- | --- |
| `model` | file of the model |
| `origin` | its position |
| `angle` or `rotation` | turns it around the vertical axis, or in any direction with a 3x3 matrix |
| `skin` | replaces its materials |
| `noshadows` | `1` if it has no shadow |
| `solid` | `0` if nothing collides with it |
| `clipmodel` | another model for collisions, such as one with fewer triangles |
| `merge` | `1` if it's drawn together with the meshes of the level |

`merge` is for models that are only there once or twice, such as a rock or a statue. Pieces that are close to each other
and have the same material are then drawn at once. It doesn't work for animated models, for models with `noshadows`, or in
a switchable prefab. Each merged copy takes memory of its own, so don't use it for something that is there many times.

## Volumes

Some entities change something inside of a place. Each has its own size and can overlap the others, and none of them is
needed for a level to work. They don't need compiling.

| Entity | |
| --- | --- |
| `sound_volume` | reverb, and where sound can't get through |
| `location_volume` | the name of the place, for the HUD |
| `environment_volume` | brightness, bloom and colors of the picture |
| `env_probe` | ambient light and reflections, see [Materials](Materials.md) |

The first three have volumes as their shape. Several volumes make a shape with corners. Where two entities of the same
kind overlap, the smaller one counts.

### Sound

```
entity sound {
	classname	sound_volume
	origin		0 0 0
	reverb		hall
	volume {
		...
	}
}
entity to_relay {
	classname	sound_opening
	origin		0 0 0
	volume {
		...
	}
}
```

A `sound_volume` alone gives a place a reverb. With a `sound_opening` next to it, it's also closed off: sound only gets in
and out through its openings, and seems to come from there. That's for the inside of a building, where a sound in the next
room shouldn't be heard through the wall. Everything outside of these volumes is one big place.

A `sound_opening` has one volume that fills the opening between two sound volumes, or between one and the place around it.
It has to come within 16 units of both. If a sound volume has one opening, it needs one everywhere that sound should get
through.

A door that touches an opening when the level starts muffles the sound while it's shut. Triggering the opening does that
too, and triggering it again undoes it, for example when a wall breaks.

| Key of a `sound_volume` | |
| --- | --- |
| `reverb` | name of an effect in the level's file in `efxs/` |
| `reverb_only` | `1` if it never closes off sound, for a smaller volume inside of another one |

| Key of a `sound_opening` | |
| --- | --- |
| `closed` | `1` if it muffles sound until it's triggered, like a window that can break |

`g_showSoundVolumes 1` draws the sound volume that the player is in, and its openings in green, or in orange if they are
closed. The materials for these volumes are `textures/editor/sound_volume` and `textures/editor/sound_opening`.

### Place names

While the player is in a `location_volume`, the HUD has its key `location` in the state `location`. Its material is
`textures/editor/location_volume`.

### Brightness and colors

The level's `environment` says how the picture looks, see [Environments](Environments.md). An `environment_volume` selects
another one while the player's view is inside:

| Key | Default | |
| --- | --- | --- |
| `environment` | | the environment. Without it, the volume has the engine's defaults |
| `fade` | 1 | seconds that the change takes when the view gets in, and when it leaves for a place without another volume |

After a teleport, or a cut to a camera farther than 256 units away, the change is immediate. The material is
`textures/editor/environment_volume`.

Fog doesn't need a volume of its own, because it's a `light_volume` with a fog material, see [Lights](Lights.md).

## Distances

In the `settings` of a level:

| Setting | |
| --- | --- |
| `sendDistance` | in multiplayer, players don't get what is farther away than this |
| `wakeDistance` | AI and other expensive entities rest while no player is this close |

Both are `0` normally, which means that there is no limit. Lights are always sent. Walls make no difference, so players
also get what is behind them.

## Ids

Meshes, volumes, models, entities and placed prefabs have an id that never changes, so tools can recognize them
after they were renamed or moved. Entities refer to each other by name.

If you write a file by hand, leave the ids out. Everything without one, or with one that something else in the
file already has, gets a new one when the game or a tool saves the file.

## Old maps

The engine doesn't load `.map` files. `mapcompiler` turns the ones of _Doom 3_ editors such as DarkRadiant into levels:

`mapcompiler -import /path/to/old.map /path/to/MyGame start`

This makes `maps/start.level` with one prefab, `maps/start/main.prefab`. It doesn't replace a level that already exists.
Brushes and patches become meshes, and brushes without a visible side become volumes. Those that only separated areas are
left out. Lights become the kind of [light](Lights.md) that fits, and their brightness is a guess. Only the map is converted. The project needs its own materials, models and entity definitions.
