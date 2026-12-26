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

`g_reloadScripts 0` turns this off. The console command `reloadScripts` does it by hand.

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

Script classes can also inherit from each other.

The engine calls these functions if a class has them:

| Function | |
| --- | --- |
| `void Spawn()` | when the entity spawns. Other entities of the map may not exist yet, and it can't wait |
| `void Main()` | in a thread of its own, which starts when the whole map has spawned. It can wait |
| `void Think()` | every frame, after the C++ code of the entity. It can't wait |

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

The console command `writeScriptApi` writes a list of all classes and functions to `script_api.txt` in the save folder.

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

## Errors

A script error stops the function that caused it and shows the file, the line and the functions that led there in the
console. The rest of the game goes on. An entity whose `Think` had an error doesn't think anymore. A loop that never
waits is an error too.

## Console commands

| Command | |
| --- | --- |
| `scriptExec "Print( 'text' )"` | runs a line of script. Strings use single quotes here |
| `reloadScripts` | compiles the scripts again |
| `listScriptThreads` | all threads and what they are waiting for |
| `listScriptClasses` | the entity classes of the project |
| `writeScriptApi` | writes the list of all classes and functions |

## Limits

- If the scripts changed after a game was saved, loading it works like changing them while the map runs, so a thread can
  start again.
- Actors and their AI still use _Doom 3_'s script language. Its files end in `.script`, and `script/main.script` is
  where they start.
