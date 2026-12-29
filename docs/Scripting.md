# Scripting

Games are written in [AngelScript](https://www.angelcode.com/angelscript/), a language that looks much like C++. Its
[manual](https://www.angelcode.com/angelscript/sdk/docs/manual/doc_script.html) describes the language itself.

All `.as` files in the `script/` and `maps/` folders of the project and the engine are compiled together. They see each
other's classes and functions without includes, so names have to be unique in the project.

The scripts are compiled when the engine starts. If they have errors, the console shows the file and line, and the
engine keeps using the last version that worked.

### Changing scripts while a map runs

The engine compiles the scripts again when a file is saved, and the map goes on with the new version. Variables keep
their values, new ones get their default, and ones that have another type now start with their default again. `const`
variables always have the value from the file.

A thread goes on where it was if the functions that it was running have the same statements and variables, so changing
a number or a text doesn't disturb it. Otherwise it starts from the beginning, or ends if its function is gone. The
console says which threads that happened to. `Spawn` isn't called again.

`g_reloadScripts 0` turns this off. The console command `reloadScripts` does it by hand. Neither works in a
multiplayer game, because all computers need the same scripts.

## Entity classes

Every entity class of the C++ code has a script class with the same name. A script class can inherit from it, and an
entity definition uses the script class as its `spawnclass`:

```
class RelayCore : idRotater {
	void Main() {
		while( DistanceTo( GetLocalPlayer() ) >= 72 ) {
			Wait( 0.1 );
		}
		Hide();
	}
}
```

```
entityDef relay_core {
	"spawnclass"		"RelayCore"
	"speed"				"60"
}
```

Script classes can also inherit from each other. `idEntity` itself can't be used for this, so something simple with a model
inherits from `idStaticEntity`.

The engine calls these functions if a class has them:

| Function | |
| --- | --- |
| `void Spawn()` | when the entity spawns. Other entities of the map may not exist yet, and it can't wait |
| `void Main()` | in a thread of its own, which starts when the whole map has spawned. It can wait |
| `void Think()` | every frame, after the C++ code of the entity. It can't wait. See [frame rate](#frame-rate) |
| `int TakeDamage( idDeclDamage@ damage, int amount, idEntity@ inflictor, idEntity@ attacker )` | something damages the entity. Returns how much health it loses. See [damage](#damage) |
| `void ClientMain()` | like `Main`, but for what players see and hear. See [multiplayer](#multiplayer) |
| `void ClientThink()` | like `Think`, but for what players see and hear |

### Fields

A description in front of a variable makes it a field, which the entity definition and the map can set with a key of the
same name:

```
class RelayCore : idRotater {
	[field "distance at which the player picks it up" min 0]
	float		pickupDistance = 72;

	[field "light that goes out when the core is picked up"]
	idLight@	glow;
}
```

```
entityDef relay_core {
	"spawnclass"		"RelayCore"
	"pickupDistance"	"100"
}
```

The variable has the value of its key when `Spawn` runs, or its own default if there is no key. Variables that hold
other entities take the name of the entity, and are set before `Main` starts, because the other entity may not exist
when `Spawn` runs.

Fields can be `bool`, `int`, `float`, `idStr`, `idVec3`, `idAngles`, an `enum` or a handle to an entity class. These
options can follow the description:

| Option | |
| --- | --- |
| `min 0 max 10` | limits for numbers, also only one of them. Editors use them, the game doesn't check them |
| `key "name"` | the key has another name than the variable |
| `color` | an `idVec3` that is a color |
| `decl "material"` | an `idStr` with the name of a decl of this type |
| `choice "a" "b"` | an `idStr` that is one of these |
| `flags "a" "b"` | an `idStr` with any of these, separated by spaces, or `none` |
| `file "gui"` | an `idStr` with the name of a file with one of these extensions |
| `replicated` | the clients get the value in multiplayer games, see [variables](#variables) |
| `model`, `entity`, `function` | an `idStr` with the name of a model, an entity or a script function |

The keys of the C++ classes are described in a similar way, with `KEY` at a variable of the class, or in tables like
`FIELD_TABLE( idDoor )` in `neo/game/Mover.cpp`. The console command `listFields func_door` lists all keys that an
entity type can have, with their type, default and description. Editors get the same list from
`gameEdit->GetEntityFields()`.

An entity definition can describe more keys, for example ones that a script reads with `GetKey`:
`"editor_float height"  "how high it flies"`.
`"editor_volume"  "textures/common/trigger"` makes the map editor give a new entity a volume with this material.

### Events

The functions of the C++ classes are their events, with an upper case first letter: the `distanceTo` event is
`DistanceTo` in scripts. A script class can replace them, and the C++ code then calls the script. The C++ version is
still there under the name of the parent class:

```
class LoudDoor : idDoor {
	void Activate( idEntity@ activator ) {
		Print( activator.GetName() + " opened " + GetName() );
		idDoor::Activate( activator );
	}
}
```

`Activate` runs when something triggers the entity and `Touch` when something touches it. All entities have these two.

The console command `writeScriptApi` writes a list of all classes, functions and constants to `script_api.txt` in
the save folder.

### References to entities

`FindEntity( name )` returns an `idEntity@`. Use a cast to call functions of a more specific class, which gives null if
the entity has a different one:

```
idLight@ light = cast<idLight>( FindEntity( "gate_light" ) );
if ( light !is null ) {
	light.Off();
}
```

An entity can be removed while a script still has a reference to it. Using it is then a script error, and `IsValid()`
tells if it still exists.

`GetKey`, `GetIntKey`, `GetFloatKey`, `GetVectorKey` and `GetEntityKey` read the keys of an entity.

### Signals

A script can react to an entity without having its class. `SetSignal` starts a function as a new thread each time
something happens to the entity:

```
SetSignal( FindEntity( "gate" ), SIG_MOVER_POS2, threadFunc_t( this.OnGateOpen ) );
```

The command `writeScriptApi` lists the signals with the other constants. The function stays set until `ClearSignal( entity, signal )` or until
the entity is removed.

## Players and AI

The script class of a player inherits from `idPlayer` and the one of a monster or another character from `idAI`. What
these do is written as states, which are functions of the class without parameters:

```
class Guard : idAI {
	void Spawn() {
		SetState( "state_Idle" );
	}
	void state_Idle() {
		AnimState( ANIMCHANNEL_TORSO, "Torso_Idle", 4 );
		while( !AI_ENEMY_VISIBLE ) {
			WaitFrame();
		}
		SetState( "state_Attack" );
	}
	void state_Attack() {
		AnimState( ANIMCHANNEL_TORSO, "Torso_Attack", 4 );
		WaitAction( "attack" );
		SetState( "state_Idle" );
	}
	void state_Killed() {
		Wait( 5 );
		Remove();
	}

	void Torso_Idle() {
		PlayCycle( ANIMCHANNEL_TORSO, "idle" );
	}
	void Torso_Attack() {
		PlayAnim( ANIMCHANNEL_TORSO, "attack" );
		while( !AnimDone( ANIMCHANNEL_TORSO, 4 ) ) {
			WaitFrame();
		}
		FinishAction( "attack" );
		AnimState( ANIMCHANNEL_TORSO, "Torso_Idle", 4 );
	}
}
```

A character has one state for what it does and one for each animation channel. Each runs in its own thread, but only
while the character thinks, so it stops while a monster is far away from the player. States can wait.

| Function | |
| --- | --- |
| `SetState( name )` | ends the current state right away and goes on with another one. An empty name only ends it |
| `SetNextState( name )` | goes on with another state as soon as the current one waits or returns |
| `AnimState( channel, name, blendFrames )` | the same as `SetState` for an animation channel |
| `WaitAction( name )` | waits until something calls `FinishAction` with the same name. Only for AI |
| `WaitMove()` | waits until the AI has arrived. Only for AI |

`state_Killed` is the state that an AI gets when it dies. Players get the animation states `Legs_Death` and
`Torso_Death`, and `impulse_20` runs when the player presses the key for impulse 20. All of these are optional.

A player that respawns in multiplayer keeps its variables. Its threads end, and `Spawn`, `Main` and `ClientMain` run again.

Variables like `AI_PAIN` and `AI_ONGROUND` tell what happens to the character. `writeScriptApi` lists them.

### Frame commands

Animations call functions with frame commands in the model declaration. `object_call` is for a function of the
entity, and `call` is for one of the map or a global one:

```
anim attack {
	file	models/guard.glb:attack
	frame	12 object_call Swing
}
```

A function of an entity class can also be a frame command itself, with values that follow its name. Put
`[frameCommand "description"]` in front of it:

```
class Guard : idAI {
	[frameCommand "shakes the view of players who are close"]
	void Stomp( float distance, idStr sound ) {
		...
	}
}
```

```
anim attack {
	file	models/guard.glb:attack
	frame	12 Stomp 200 guard_stomp
}
```

The parameters can be `bool` (as 0 or 1), `int`, `float` and `idStr`, without `&` because the function can wait. For a
text with spaces, put the whole value in quotes and the text in single ones: `frame "12 Say 'Who goes there?'"`. A
function with the same name in a class that inherits from this one replaces it. `listFrameCommands` lists all commands,
also those of scripts.

## Maps

The rules of a map are a script class for its worldspawn entity. The map sets it with the `spawnclass` key of the
worldspawn:

```
class RelayMap : idWorldspawn {
	void Main() {
		StartThread( threadFunc_t( this.RunLift ) );
	}
	void RunLift() {
		...
	}
	void PowerUp() {
		...
	}
}
```

A trigger with `"call" "PowerUp"` starts that function in a thread. GUIs do the same with `runScript`. If the class of
the worldspawn has no function with that name, they use a global one.

The names of entities in a prefab have the name of the prefab in front, such as `FindEntity( "hall/gate" )`. Scripts can
also [enable and disable prefabs](./Levels.md#enabling-and-disabling).

## Decl types

A class that inherits from `idDecl` is a new type of decl with the same name. Its fields are the keys. The description in
front of the class is optional, and the editor shows it where the type of a new decl is chosen:

```
class FireMode {
	idStr		name;

	[field "shots per second" min 0]
	float		rate = 1;
}

[decl "what a weapon fires, and how"]
class WeaponDef : idDecl {
	[field "health that a hit takes" min 0]
	int			damage = 10;

	[field "sounds of a shot, one is picked at random" decl "sound"]
	array<idStr> sound;

	[field "definition of the weapon it can be upgraded to"]
	WeaponDef@	upgrade;

	[field "ways to fire"]
	array<FireMode@> mode;
}
```

The decls are in `.decl` files, usually in `decls/`, in the [common format](./Decls.md):

```
WeaponDef pistol {
	damage 25
	sound pistol_shot1
	sound pistol_shot2
	upgrade rifle

	mode "burst" {
		rate 10
	}
}
```

```
WeaponDef@ pistol = cast<WeaponDef>( FindDecl( "WeaponDef", "pistol" ) );
```

These types can be fields of a decl, in addition to those of entities:

| Type | Key |
| --- | --- |
| a handle to a decl class | the name of a decl. Entity classes can have these fields too |
| `array` of any type except a handle to a class | repeated, with one entry per line |
| `array` of handles to a class | a block for each object, with the fields of the class. If the class has an `idStr name`, it gets the name of the block |

Decls exist without a map, so they can't hold entities.

| Function | |
| --- | --- |
| `idDecl@ FindDecl( type, name )` | null if there is no such decl |
| `int GetNumDecls( type )`, `idDecl@ GetDecl( type, index )` | for lists of all decls of a type. `GetDecl` can return null for a decl that was removed from its file |
| `const idStr GetName()` | name of a decl |

Everyone who asks for a decl gets the same object, so a change to it is visible everywhere, and savegames only store its
name. `reloadDecls` reads changed files and sets the new values in the same objects.

Global variables can't call `FindDecl` for their first value, because the scripts are compiled before the decls are
read. An `abstract` class isn't a type, but others can inherit its fields.

`TableLookup( name, input )` returns the value of a [table](./Decls.md#tables), for example for a fade or the speed of a
movement. It's an error if there is no such table.

### Damage

[Damage decls](./Decls.md#damage) are a type that the engine has. Its class is `idDeclDamage`, and a class that inherits
from it adds fields to all of them:

```
class GameDamage : idDeclDamage {
	[field "seconds that it burns" min 0]
	float		burnTime;
}
```

```
damage flamethrower {
	damage 5
	burnTime 3
}
```

```
GameDamage@ fire = cast<GameDamage>( FindDecl( "damage", "flamethrower" ) );
```

All damage decls are then objects of this class. Only one class can do that, or several that inherit from each other. The
fields of the engine are properties with the same names, such as `fire.damage`, and scripts can only read them.

The engine calls `TakeDamage` of an entity for everything that damages it, such as shots, explosions, triggers and falls.
It can start something of its own, and it returns how much health the entity loses. This player burns, and wears armor
that takes half of all other damage:

```
class BurningPlayer : idPlayer {
	float		burnEnd = 0;
	float		nextBurn = 0;
	idEntity@	burnAttacker;

	int TakeDamage( idDeclDamage@ damage, int amount, idEntity@ inflictor, idEntity@ attacker ) {
		GameDamage@ gameDamage = cast<GameDamage>( damage );
		if ( gameDamage.burnTime > 0 ) {
			burnEnd = GetTime() + gameDamage.burnTime;
			nextBurn = GetTime() + 1;
			@burnAttacker = attacker;
		}
		return damage.GetName() == "burn" ? amount : amount / 2;
	}

	void Think() {
		if ( health > 0 && GetTime() < burnEnd && GetTime() >= nextBurn ) {
			nextBurn += 1;
			Damage( this, null, burnAttacker, idVec3( 0, 0, 0 ), "burn" );
		}
	}
}
```

- `amount` already includes god mode, so it can be 0. For characters it also includes the scale and the place of the hit.
- `GetName()` of a decl is in lower case, however its file writes it.
- `inflictor` is what hit the entity, such as a rocket, and `attacker` is who fired it. Both can be null.
- Only the server calls it. It can't wait.
- It is also called for dead characters, whose `health` is 0 or less.
- Returning 0 prevents the loss of health. Players still get the knockback and the effects on their view.
- If it damages an entity itself, that entity's `TakeDamage` is called too, so an entity that always damages itself in
  it never ends and causes an error.

## Shapes for the map editor

The boxes, cylinders and stairs that the [map editor](../neo/tools/editor/README.md#creating-something) creates are script
classes in [`MeshShapes.as`](../base/script/MeshShapes.as). A class of your own with `[shape]` in front is in the same list:

```
[shape "a table with four legs"]
class TableShape : idMeshShape {
	[field "how thick the top is" min 1]
	float	top = 4;

	[field "how thick the legs are" min 1]
	float	leg = 4;

	void Build( idMeshBuilder@ mesh, const idVec3 &in size ) {
		Box( mesh, idVec3( 0, 0, size.z - top ), idVec3( size.x, size.y, top ) );
		for ( int i = 0; i < 4; i++ ) {
			idVec3 corner( i % 2 == 0 ? 0 : size.x - leg, i < 2 ? 0 : size.y - leg, 0 );
			Box( mesh, corner, idVec3( leg, leg, size.z - top ) );
		}
	}

	void Box( idMeshBuilder@ mesh, const idVec3 &in start, const idVec3 &in size ) {
		array<idVec3> floor = { start, start + idVec3( size.x, 0, 0 ), start + idVec3( size.x, size.y, 0 ), start + idVec3( 0, size.y, 0 ) };
		mesh.Extrude( floor, idVec3( 0, 0, size.z ) );
	}
}
```

`Build` fills the box from `0 0 0` to `size`, with Z up. The `[field]` variables are the settings in the editor, with the
same [descriptions](#fields) as those of entities. If the class inherits from `idTurnedShape`, it also gets settings to turn
it, and the engine does the turning.

| `idMeshBuilder` | |
| --- | --- |
| `Extrude( outline, direction )` | something solid from a flat outline, which can be concave |
| `Revolve( outline, center, scale, sides, startAngle = 0, arc = 360 )` | turns an outline around a vertical axis. The X of its points is the distance from the axis and Z is the height. The outline has to go around counter-clockwise if X points to the right and Z up |
| `AddFace( points )` | one flat face. Its points are counter-clockwise from the front |
| `SetMaterial( name )` | for the faces that follow. An empty name is the material chosen in the editor |
| `SmoothEdges( angle = 45 )` | shades edges as a round surface if the angle between their faces is smaller |
| `Flip()` | turns all faces around |

The level stores the finished mesh, so the game never runs these classes, and a level still loads if one is gone. A mesh
that is already in a level only changes when you change its settings, or with *Rebuild All Shapes*.

## Threads

A thread can stop for a while and go on in a later frame. `Main`, functions that triggers call, and functions that are
started with `StartThread` are threads.

| Function | |
| --- | --- |
| `Wait( seconds )`, `WaitFrame()` | |
| `WaitFor( entity )` | waits until a mover has stopped, or the entity was removed |
| `int StartThread( function )` | returns the number of the thread |
| `WaitForThread( thread )`, `KillThread( thread )` | |

A thread that runs a function of an entity ends when the entity is removed.

### Frame rate

The number of frames per second depends on the display and on `com_engineHz`, and it can change while the game runs.
`Think` runs once per frame, and so does a loop with `WaitFrame`. To move or change something at the same speed
everywhere, multiply by `GetFrameTime()`, which is the length of the frame in seconds:

```
void Think() {
	heat = Max( 0, heat - 20 * GetFrameTime() );	// cools down by 20 per second
}
```

`Wait( seconds )` takes the same time at any rate.

## Multiplayer

The server runs the game. The clients show it, and get what changes from the server. A player can host the game on their
own computer, which is then the server and also shows the game. A dedicated server has no player.

| | Single player | Player who hosts | Dedicated server | Client |
| --- | --- | --- | --- | --- |
| `Main`, `Think`, events like `Activate` | yes | yes | yes | no |
| `ClientMain`, `ClientThink` | yes | yes | no | yes |
| `Spawn` | yes | yes | yes | yes |
| `IsServer()` | true | true | true | false |
| `IsClient()` | false | false | false | true |

`IsMultiplayer()` is true in all of them except for single player. `GetLocalPlayer()` is the player at this computer,
and null on a dedicated server. A script that uses these in the right place works in all four cases without checking
where it runs.

A client can't spawn entities. If `Spawn` spawns others, it has to check `IsClient()` first.

### Variables

`[replicated]` in front of a variable sends it to the clients:

```
class Generator : idAnimated {
	[replicated]
	float		charge;

	[field "seconds until it is full" min 1 replicated]
	float		chargeTime = 30;

	void Think() {
		charge = Min( 1, charge + GetFrameTime() / chargeTime );
	}
	void ClientThink() {
		SetShaderParm( 7, charge );
	}
}
```

The variable can be a `bool`, `int`, `float`, `idStr`, `idVec3`, `idAngles`, an `enum` or a handle to an entity or decl
class. A handle is null on a client that doesn't have the entity yet.

Only the server should change these variables. What a client sets is replaced the next time it hears from the server. The
values are there when `ClientMain` starts, but not in `Spawn`. A client only gets the latest value, so it can miss one
that was there for a moment.

Clients get the variables of players, the world and entities without a model at any time, and those of other entities
while they could be visible to the player. An entity with a replicated variable or one of the functions below also sends
its position and whether it is hidden. Entities from the map have all of their keys on the clients. Ones that a script
spawns only have the keys of their entity definition there, so a field that `SpawnEntity` sets needs `replicated`.

All replicated variables of a class have to fit in 512 bytes. A text counts as 128, and longer ones are cut off.

### Functions

| In front of the function | Who calls it | Where it runs |
| --- | --- | --- |
| `[server]` | the client that owns the entity | on the server |
| `[client]` | the server | for the player who owns the entity |
| `[clients]` | the server | for all players |

```
class Soldier : idPlayer {
	[server]
	void BuyItem( const idStr &in name ) {
		if ( name != "medkit" || health <= 0 ) {
			return;
		}
		GiveItem( name, 1 );
		ShowMessage( "You bought a " + name );
	}
	[client]
	void ShowMessage( const idStr &in text ) {
		SetHudParm( "message", text );
	}
}
```

They are called like any other function, and always arrive in the same order. In single player they just run. The code
after the call goes on right away, so they can't return anything, and they can't wait. Their parameters can have the
same types as replicated variables, and all of them together have to fit in 512 bytes. The class can't have a second
function with the same name. A class that replaces such a function needs the same word in front of its own.

A player can change their copy of the game and send anything, so a `[server]` function has to check its parameters and
whether the player is allowed to do this right now. The server ignores calls for entities that the player doesn't own.
If `[client]` and `[clients]` functions are called on a client, they only run there. A client that joins later, or that
hasn't seen the entity yet, misses these calls. What it has to know belongs in a variable.

### Owners

Players own themselves. Other entities belong to nobody until the server calls `SetOwningPlayer( player )`, for example
for a weapon that a player picks up. `GetOwningPlayer()` returns null if there is no owner or if the player left.

### Default rules

`script/Multiplayer.as` in `base/` has rules that many games can start with: scores, a time and score limit, teams, chat and
votes to kick a player. The class of the map inherits from `MultiplayerMap` and the one of the player from `MultiplayerPlayer`:

```
class ArenaMap : MultiplayerMap {
	void PlayerKilled( idEntity@ player, idEntity@ attacker ) {
		MultiplayerMap::PlayerKilled( player, attacker );
		StartSound( "snd_killed", SND_CHANNEL_ANY, 1 );
	}
	bool CanJoinTeam( idPlayer@ player, int team ) {
		return team != player.GetTeam();
	}
}
```

A map that needs no changes can use `spawnclass MultiplayerMap` directly. These fields of the worldspawn set the rules:

| Key | |
| --- | --- |
| `numTeams` | up to 4 teams, or 0 if everyone plays alone. The default is 0 |
| `scoreLimit`, `timeLimit` | the score and the number of minutes that end a match. 0 means no limit, and both are 10 by default |
| `friendlyFire` | if players can hurt others in their team. Off by default |
| `respawnDelay` | seconds until a dead player can come back |
| `matchDelay` | seconds between the end of a match and the next one |

Everything in these classes can be replaced, such as `GetTeamName`, `Chat`, `GetMatchResult` or `NextMatch`, which
restarts the map. `guis/multiplayer.gui` is a HUD with the scores, chat and votes, and the player's definition selects
it with `"hud" "guis/multiplayer.gui"`. A HUD of your own can use the same `mp_` variables.

Until there is a menu for them, chat, teams and votes are commands in the console: `say`, `sayTeam`, `joinTeam`,
`voteKick`, `vote` and `listPlayers`.

[Arena](../samples/arena) is a small game with these rules.

### Rules of your own

The default rules are made with functions that the engine calls on the server. A game that works differently can inherit from
`idWorldspawn` and `idPlayer` and use these directly:

| Function of the map | |
| --- | --- |
| `idStr AllowPlayer( const idStr &in address, const idStr &in password )` | somebody wants to join. Returns the reason why they may not, or an empty text. If it isn't replaced, it checks `g_password` when `si_usePass` is on. A script error refuses the player |
| `void PlayerJoined( idEntity@ player )` | a player is in the game but not in the map yet, so this can choose a team. Also called for everyone when a map starts or restarts, and `player.IsNewPlayer()` tells the difference |
| `idEntity@ SelectSpawnPoint( idEntity@ player )` | returns the entity where the player appears |
| `void PlayerLeft( idEntity@ player )` | the player is about to be removed |
| `void PlayerKilled( idEntity@ player, idEntity@ attacker )` | the attacker is null if there is none. Also called in single player |
| `bool CanDamagePlayer( idEntity@ player, idEntity@ attacker )` | false protects the player, for example from their own team |

The entities are handles to `idEntity`, so they need a cast to `idPlayer` or the class of the player.

| Function of the player | |
| --- | --- |
| `GetPlayerNum()` | number of the player, starting at 0. `GetPlayer( num )` finds the player with a number, or returns null |
| `GetUserInfo( name )` | a setting that the player chose, such as `ui_name`. Players can send any text, so don't trust it |
| `GetTeam()`, `SetTeam( team )` | the team, from 1. 0 means no team. All computers know it |
| `GetPing()` | in milliseconds. Only the server knows it |
| `Respawn()` | brings the player back in the next frame, at a new place and with full health |
| `Kick()` | removes the player from the server |
| `void UpdateRespawn()` | the engine calls this in every frame while the player is dead. It decides when to call `Respawn` |

Without a `SelectSpawnPoint` of its own, a map chooses one of its `info_player_spawn` entities. Their key `team`
reserves them for a team. Players without a team can use all of them.

### Finding and joining servers

The engine has no server browser. A game makes its own with these functions:

| Function | |
| --- | --- |
| `SearchServers()` | forgets the servers found before and searches the local network |
| `bool QueryServer( const idStr &in address )` | asks a single server, which is added to the list if it answers. False if the address can't be found. A name is looked up first, and the game waits for that |
| `IsSearchingServers()` | true for two seconds after the last search or question |
| `GetNumServers()` | how many have answered. The numbers below start at 0 |
| `GetServerAddress( num )`, `GetServerPing( num )` | the address for `connect`, and the ping in milliseconds |
| `idDict GetServerInfo( num )` | what the server tells about itself, such as `si_name`, `si_mapName`, `si_maxPlayers` and `si_usePass` |
| `GetNumServerPlayers( num )` | how many players it has |
| `GetServerPlayerName( num, player )`, `GetServerPlayerPing( num, player )` | one of them |

```
void ListServers() {
	SearchServers();
	while( IsSearchingServers() ) {
		WaitFrame();
	}
	for( int i = 0; i < GetNumServers(); i++ ) {
		idDict info = GetServerInfo( i );
		Print( GetServerAddress( i ) + ": " + info.GetString( "si_name" ) + ", " + GetNumServerPlayers( i ) + " players" );
	}
}
```

A server also sends every cvar with the flag `CVAR_SERVERINFO`, so a game can add its own, like the kind of match. Servers
can send any text, so don't trust it.

The rest are commands: `ExecuteCommand( "connect " + address )` joins a server, `ExecuteCommand( "spawnServer" )` starts
one with the map in `si_map`, and `ExecuteCommand( "disconnect" )` leaves. The cvar `password` holds the password that
is sent.

`GetConnectionError()` tells why the last connection failed or ended, and `GetConnectionErrorText()` has the text for
the player. They keep the reason until the next connection or `ClearConnectionError()`:

| Error | |
| --- | --- |
| `CONNECTION_OK` | nothing went wrong, or the player left |
| `CONNECTION_BAD_ADDRESS` | the address can't be found. A game that is running goes on |
| `CONNECTION_NO_ANSWER` | nothing answered for `net_clientConnectTimeout` seconds, which is 30 by default |
| `CONNECTION_SERVER_FULL`, `CONNECTION_NOT_READY` | no room, or the server is loading a map. The engine keeps trying until the player leaves |
| `CONNECTION_BAD_PASSWORD` | the password is wrong or missing |
| `CONNECTION_REFUSED` | `AllowPlayer` refused the player. The text is what it returned |
| `CONNECTION_BAD_VERSION` | the server has another version of the game or the engine |
| `CONNECTION_KICKED` | the server removed the player |
| `CONNECTION_CLOSED` | the server ended or dropped the player for another reason |
| `CONNECTION_LOST` | the server stopped answering |

The engine shows these errors in message boxes and asks for passwords. A game that does this itself turns them off
with `net_showMessages 0`.

Scripts only run while a map is loaded, and connecting to a server ends the current map. A browser therefore needs a
map that serves as the main menu. With its name in `com_menuMap`, the engine loads that map again when a connection
fails or ends, and its script can then show the error. Both cvars can be set in the project's `project.cfg`.

## Errors

A script error stops the function that caused it and shows the file, the line and the functions that led there in the
console. The rest of the game goes on. An entity whose `Think` had an error doesn't think anymore. A loop that never
waits is an error too.

## Watching values

`Print` writes to the console. For a value that changes all the time, `ShowDebugStat` shows it in the
[debug overlay](../Configuration.md#debug-overlay) at the top right of the screen instead:

```
ShowDebugStat( "Lift", "speed", "" + speed );
```

The first parameter is the heading that the value goes under. Call it in every frame, for example in `Think`. The value
disappears when the calls stop.

To switch values on and off with the command `stat`, declare a group with a global variable, and ask if it's shown:

```
idStatGroup stat_lifts( "lifts", "speed of the lifts" );

void Think() {
	if ( stat_lifts.IsShown() ) {
		ShowDebugStat( "Lift", "speed", "" + speed );
	}
}
```

Then `stat lifts` shows and hides them, and `stat` lists the group with its description. In C++ it's
[almost the same](Cpp.md#showing-values).

## CVars and commands of a game

Scripts declare cvars and console commands with global variables:

```
idCVar g_liftSpeed( "g_liftSpeed", "100", CVAR_FLOAT | CVAR_ARCHIVE, "speed of the lift", 10, 500 );
idCVar g_difficulty( "g_difficulty", "normal", 0, "difficulty", array<idStr> = { "easy", "normal", "hard" } );
idCommand openGate( "openGate", OpenGate_f, 0, "opens a gate: openGate <name>" );

void OpenGate_f( const idCmdArgs &in args ) {
	idDoor@ gate = cast<idDoor>( FindEntity( args.Argv( 1 ) ) );
	if ( gate !is null ) {
		gate.Open();
	}
}
```

The parameters of a cvar are its name, default, flags and description, and then a minimum and maximum or a list of the
values it can have. The flags are the ones that C++ has. `CVAR_BOOL`, `CVAR_INTEGER` and `CVAR_FLOAT` set the type, and
without one it is a text. `CVAR_ARCHIVE` keeps the value when the player quits. Savegames don't include cvars.

`g_liftSpeed.GetFloat()` reads the value and `SetFloat` changes it. `GetString`, `GetBool` and `GetInteger` work the
same way.

`FindCVar( "g_gravity" )` returns an `idCVar@` for any cvar, also the ones of the engine, or null if there is none.
`ExecuteCommand( "map relay" )` runs any command, after everything that is already waiting in the console.

Commands of scripts only work while a map is running. Their function can't wait, but it can start a thread. With
`CMD_FL_CHEAT` a command doesn't work in multiplayer unless cheats are allowed.

A project can hide them from players in shipping versions like the ones of the engine, see
[Projects.md](Projects.md#shipping-versions). Scripts can still use hidden ones.

When the scripts change while a map runs, new cvars and commands appear and removed ones disappear. A cvar that had
its default value gets the new default, and one that was changed keeps its value.

## Console commands

| Command | |
| --- | --- |
| `scriptExec "Print( 'text' )"` | runs a line of script. Strings use single quotes here |
| `reloadScripts` | compiles the scripts again |
| `listScriptThreads` | all threads and what they are waiting for |
| `listScriptClasses` | the entity classes of the project |
| `listFields <entityDef>`, `listFields <decl type> [block]` | all keys that an entity type or a decl type can have |
| `reloadDecls` | reads the decl files that changed, are new or were deleted |
| `writeScriptApi` | writes the list of all classes and functions |

## Limits

- Clients don't predict what scripts do. The effect of a `[server]` function is visible after the way to the server and
  back.
- If the scripts changed after a game was saved, loading it works like changing them while the map runs, so a thread can
  start again.
