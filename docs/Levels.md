# Levels

A level is a list of prefabs. A prefab is a file with brushes, patches, models and entities, and it can contain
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
can be played right away, and [compiling](./Projects.md#levels) it makes it draw faster.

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
| `model` | a model without an entity, see [Placed models](#placed-models) |
| `prefab` | another prefab, see below |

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
| `enabled` | `0` if it isn't there when the level starts. See [Enabling and disabling](#enabling-and-disabling) |
| `load` | `always` or `script`. Prefabs with `script` are meant to be loaded by the game's scripts when it needs them. That isn't possible yet, so they are loaded together with the level |

An `override` changes keys of one entity or model in this copy. For something in a prefab inside the prefab, its name
is like `post/bulb`. A change to the file of a prefab changes all of its copies, except for keys with an override.

### Names

The names of entities get the name of the prefab in front. The light in the example is `lamp_12/bulb`, and if that lamp
is in the prefab `hall`, it is `hall/lamp_12/bulb`. Scripts use this full name.

A key of an entity can refer to other entities by their name in the same prefab, so in the file of the lamp it's
still `bulb`. If there is none with that name, it's looked up in the prefab around it, and at last in the level.
An entity in the prefab `start` can have `hall/gate` as its target, for example.

### Enabling and disabling

Scripts can switch every prefab in a level:

```
SetPrefabEnabled( "hall/night_lights", true );
SetPrefabEnabled( "*/night_lights", true );		// in all prefabs that have one
if ( IsPrefabEnabled( "hall" ) ) {
```

What is in a prefab is only there while the prefab and those around it are enabled. The change happens at the start of
the next frame. In multiplayer the server decides.

The entities of a disabled prefab are removed. When it's enabled again, they start from the beginning, except for
those that the game had removed itself, such as an item that was picked up.

Brushes and patches normally become a part of the world and can't be removed. If the prefab has the key `enabled`,
with `0` or `1`, they become an entity with the name `<prefab>/geometry` instead. They don't seal the level against
[leaks](./Projects.md#levels) then. Without the key, disabling a prefab leaves its brushes in the level, and the console
warns about it. [Rooms and doorways](#rooms-and-doorways) also stay when their prefab is disabled.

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

## Rooms and doorways

A level works without them. They are for places that are closed off from each other, such as the inside of a building:

- Sound goes through doorways instead of walls, and is muffled by closed doors.
- In multiplayer, players only get what is in rooms that they could see into.
- AI and other expensive entities rest while closed doors separate them from all players.
- The HUD can show the name of the place, in its state `location`.

What is drawn doesn't depend on them.

```
entity room {
	classname	room
	origin		0 0 0
	location	Generator hall
	brush {
		...
	}
}
entity to_relay {
	classname	doorway
	origin		0 0 0
	brush {
		...
	}
}
```

The brushes of a `room` fill its inside, up to the walls. Several brushes make a room with corners, and they can
overlap. In a room inside another one, the smaller counts. Everything that is in no room, like the space around a
building, is one big place of its own.

A `doorway` has one brush in the opening between two rooms, or between a room and the space around it. It has to come
within 16 units of both. Its shape matters for what can be seen through it, so it should fill the opening. Every opening
of a room needs one, windows included. If one is missing, things behind it aren't sent to the players in the room.

A door that touches a doorway when the level starts closes it while the door is shut. Triggering the doorway opens or
closes it too, for example when a wall breaks.

| Key of a room | |
| --- | --- |
| `location` | name of the place, which the player sees |
| `open` | `1` if the room only gives the place a name, even next to a doorway |

A room without a doorway only gives the place a name as well.

| Key of a doorway | |
| --- | --- |
| `closed` | `1` if it starts closed |
| `window` | `1` if it muffles sound until it's triggered, but can be seen through |

The materials `textures/editor/room` and `textures/editor/doorway` are for these brushes. `g_showRooms 1` draws the
rooms that can be seen from the player's room, and the doorways in green if they are open or orange if they are closed.
Neither needs compiling.

Large open levels can use distances instead, in the `settings` of the level:

| Setting | |
| --- | --- |
| `sendDistance` | in multiplayer, players don't get what is farther away than this |
| `wakeDistance` | AI and other expensive entities rest while no player is this close |

Both are `0` normally, which means that there is no limit. Lights are always sent.

## Ids

Brushes, patches, models, entities and placed prefabs have an id that never changes, so tools can recognize them
after they were renamed or moved. Entities refer to each other by name.

If you write a file by hand, leave the ids out. Everything without one, or with one that something else in the
file already has, gets a new one when the game or a tool saves the file.

## Old maps

The engine doesn't load `.map` files. `mapcompiler` turns the ones of _Doom 3_ editors such as DarkRadiant into levels:

`mapcompiler -import /path/to/old.map /path/to/MyGame start`

This makes `maps/start.level` with one prefab, `maps/start/main.prefab`. It doesn't replace a level that already exists.
Only the map is converted. The project needs its own materials, models and entity definitions.
