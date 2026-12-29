# C++ code in projects

A project can have C++ code of its own, for things that scripts can't do or are too slow for. Most games don't need any:
[scripts](./Scripting.md) can add entity types, decl types, commands and CVars. Without C++ code a project needs no
compiler, and its scripts can be changed while the game runs.

Building it takes the source of the engine and a compiler, see [Compiling](../README.md#compiling).

## Adding C++ code

```
./build.py addcpp path/to/MyGame
./build.py run path/to/MyGame
```

`addcpp` adds an example entity to the project, in `source/` and `content/def/`, and sets `gameLibrary` in the project
file. `run` builds the engine and the project, and starts the game. `build path/to/MyGame` only builds.

All `.cpp` files in `source/` and the folders below it are compiled. Together with the framework in `neo/game/` they
become a library in `binaries/`, which the engine loads instead of its own. Other people have to build it too, so leave
`binaries/` out of version control.

A library only works with the version of the engine that it was built with. Build the project again after changing the
engine. The engine doesn't load a library that was built with other versions of the headers that both use, and says so.

## What the code can do

It's the same as adding files to `neo/game/`, and can use everything in there.

- **Entity types:** a class that inherits from `idEntity` or another entity class. Scripts get a class with the same
  name, so they can use it, inherit from it and replace its functions.
- **Functions for scripts:** each event of the class is a script function with an upper case first letter. C++ functions
  and variables can be used in scripts too, see [below](#functions-types-and-values-for-scripts).
- **Keys:** `KEY` in front of a variable fills it from the entity definition and the map, see
  [below](#keys-and-savegames).
- **Commands and CVars:** a static `idCommand` or `idCVar` works in any file, see `neo/game/gamesys/SysCmds.h`.
- **Frame commands:** a static `idFrameCommand` adds something that animations can do, see `neo/game/anim/FrameCommand.h`.
- **Decl types:** a class that inherits from `idDecl`, see [below](#decl-types).

The files of the framework belong to the engine. If a project needs a change in one, inherit from the class or change the
engine itself.

## Keys and savegames

The class says what its variables are for, and the build makes everything else from that:

```
SAVE_MEMBERS
class ExampleEntity : public idEntity {
public:
	CLASS_PROTOTYPE( ExampleEntity );
	...

private:
	idVec3					startOrigin;
	KEY( "height", "16" )
	float					height;				// how far it moves up and down
	KEY_OPTIONS( "snd_top", FIELD_DECL, "", "sound" )
	idStr					topSound;			// played at the top
	NOT_SAVED qhandle_t		lightHandle;
};
```

`KEY` has the name of the key and its default. The variable has its value before the `Spawn` function of the class runs.
Editors and `listFields` show the comment behind the variable as the description. `KEY_RANGE( "phase", "0", 0.0f, 1.0f )`
adds a smallest and a largest value, and `KEY_OPTIONS` sets the type for the editor and its options. The types and what
the options mean are in `neo/idlib/Fields.h`. These variables can be of the type `bool`, `int`, `float`, `idStr`, `idVec3`
or `idAngles`.

They can also be an enum with `KEY_ENUM` in front of it. Its values are the choices in the editor, without the words that
all of them start with: `MOOD_CALM` and `MOOD_ANGRY` are `calm` and `angry` in a decl.

Decls work the same way. `block.SetMembers( "idDeclDamage", this )` fills the variables from the text of the decl, and
reports values that an enum doesn't have. A struct with keys is for a block inside of a decl, and an `idStrList` for a key
that can be there more than once.

A key that needs no variable gets a row in a `FIELD_TABLE` in the source file. `GetKeyBool( "start_off" )` and similar
functions for other types read it and take the default from there.

`SAVE_MEMBERS` puts all variables of the class in savegames, but not those of the classes that it inherits from. They are
found by their names when a game is loaded, so old savegames still work after a variable was added or removed. That works
for numbers, strings, vectors, enums, arrays, lists, entities, and assets like materials and models. If a type can't be
saved, the compiler reports it. Then either `NOT_SAVED` leaves the variable out, or the type gets the functions `Save` and
`Restore`.

The class only needs its own `Save` and `Restore` for what this can't do, for example to add a light to the renderer
again. They run afterwards. The console command `testSaveLoad` saves the game, loads it, saves it again and lists what is
different.

## Decl types

A [decl](./Decls.md) type is declared in its class, and no other file has to know about it:

```
// in the header
class idDeclWeapon : public idDecl {
public:
	DECL_PROTOTYPE( "weapon", "decls/weapons", "what a weapon fires, and how" )

	virtual size_t		Size( void ) const;
	virtual const char *DefaultDefinition( void ) const;
	virtual bool		Parse( const char *text, const int textLength );
	virtual void		FreeData( void );
};

// in the source file
DECL_DECLARATION( idDeclWeapon );
```

The first text is the type in the decls, the second one the folder that the editor suggests for new files, and the third
one says what the type is for in the editor's list of types. `DeclType()` returns the number of the type:

```
const idDeclWeapon *weapon = static_cast<const idDeclWeapon *>( declManager->FindType( idDeclWeapon::DeclType(), "rocketlauncher" ) );
```

`KEY` works in decls as well. `block.SetMembers( "idDeclWeapon", this )` in `Parse` fills the variables, and
`fields.AddTable( "idDeclWeapon" )` in `GetBlockFields` describes them for the editor.

The numbers are given out when the engine starts, and can be different the next time or on another computer. Files and
network messages need the name of the type instead, which `declManager->GetDeclNameFromType` returns.

## Functions, types and values for scripts

`SCRIPT_FUNCTION` makes a function that scripts can call, and `SCRIPT_METHOD` one that belongs to a class. What scripts
see is made from the C++ parameters, so there is nothing else to register. Both need `script/ScriptWrapper.h`:

```
SCRIPT_FUNCTION( ExampleEntity *, FindHighest, ( const idVec3 &origin, float radius DEFAULT( 512 ) ) ) {
	...
}

SCRIPT_METHOD( void, ExampleEntity, MoveTo, ( ExampleEntity &self, idEntity &target, idEntity *activator ) ) {
	self.SetOrigin( target.GetPhysics()->GetOrigin() );
}
```

A script calls them with `FindHighest( GetWorldOrigin() )` and `example.MoveTo( target, null )`.

| C++ | In scripts |
| --- | --- |
| `bool`, `int`, `float` | the same |
| `const idStr &`, `const idVec3 &`, `const idAngles &`, `const idDict &`, `const trace_t &` | an object that the function only reads. They are returned by value, without `const` and `&` |
| `ExampleEntity &` | an entity of this class. `null` is an error in the script |
| `ExampleEntity *` | an entity of this class or `null`, also as the type that the function returns |
| `threadFunc_t *` | a function to start with `gameLocal.scriptSystem.StartThread` |
| `DEFAULT( 512 )` | the value if the script leaves the parameter out. It's written like in a script, so an entity can have `DEFAULT( null )` |

The first parameter of a method is the object. If it's `const`, the method is `const` in scripts as well. An error in a
function is reported with `throw idScriptException( "text" )`, and the console shows the line of the script.

Scripts can read and change the variables that are marked with `SCRIPT_VAR` in the class, also private ones. They can be
of the type `bool`, `int`, `float`, `idStr`, `idVec3` or `idAngles`:

```
class ExampleEntity : public idEntity {
public:
	CLASS_PROTOTYPE( ExampleEntity );
	...

private:
	idVec3					startOrigin;		// scripts can't use this one
	SCRIPT_VAR float		height;
	SCRIPT_VAR float		cycleTime;
```

Some functions are easier to write as a script. With `SCRIPT_MIXIN( ExampleEntity )` in the C++ code, everything in the
script code `mixin class ExampleEntity_Script` becomes a part of the class. `base/script/EngineClasses.as` does this for
`idEntity` and `idAI`.

A class or struct that isn't an entity needs the mark `SCRIPT_TYPE`. The default constructor, the copy constructor, the
assignment and the destructor come from C++, and other constructors are written like functions:

```
SCRIPT_TYPE
typedef struct {
	SCRIPT_VAR idStr		label;
	SCRIPT_VAR idVec3		origin;
} waypoint_t;

SCRIPT_CONSTRUCTOR( waypoint_t, ( const idStr &label, const idVec3 &origin ) ) {
	waypoint_t result;
	result.label = label;
	result.origin = origin;
	return result;
}
```

Functions can then have the type `const waypoint_t &` as a parameter and return a `waypoint_t`. An enum only needs a mark
as well, and scripts get all its values:

```
SCRIPT_ENUM
typedef enum {
	MOOD_CALM,
	MOOD_ANGRY,
	NOT_IN_SCRIPTS MOOD_INTERNAL,
	NUM_MOODS							// names that start with NUM_ are left out too
} mood_t;
```

`mood_t` is a type of its own in scripts. With `SCRIPT_ENUM_CONSTANTS` instead, scripts only get the values, as `int`.
Constants that aren't in an enum are listed in a `.cpp` file. `SCRIPT_CONSTANT` gives a value another name:

```
SCRIPT_CONSTANTS( WAYPOINT_RADIUS, WAYPOINT_HEIGHT )
SCRIPT_CONSTANT( WAYPOINT_LIMIT, MAX_WAYPOINTS_PER_LEVEL )
```

The marks only work in headers. While the project is built, a Python script reads them and writes C++ code that describes
the marked types to the engine. It stops the build with the file and line if it can't read something, for example a bit
field or an `#if` in a class with marks. The comments in `idlib/ReflectionMarks.h` and `game/script/ScriptWrapper.h`
explain the rest, like objects that scripts only get pointers to.

Events that return a bool have the return type `'b'`, as in `idEventDef EV_IsHigh( "isHigh", NULL, 'b' )`.

## Measuring time

An `idProfileScope` adds a row to the [profiler](../Configuration.md#profiler), with the time until the end of the block.
The row is under the scope around it, for example *Entities* for code in `Think`:

```
void idWaypoint::Think( void ) {
	idProfileScope profileScope( "Waypoints" );
	...
}
```

It's only for the main thread. If it runs several times per frame, the times are added up. While `stat cpu`
isn't shown, it costs almost nothing.

## Showing values

A static `idStatGroup` in any file adds a group to the command [`stat`](../Configuration.md#debug-overlay):

```
static idStatGroup stat_waypoints( "waypoints", "how many waypoints are used" );

if ( stat_waypoints.IsShown() ) {
	common->ShowDebugStat( "Waypoints", "used", "%i", numUsed );
}
```

`ShowDebugStat` takes a heading, a name and a format like `Printf`, and has to be called in every frame. If the group has
a function as its third parameter, the engine calls it once for each picture while the group is shown.

## More libraries

If there is a file `source/project.cmake`, CMake includes it. It can change the target `project_game`:

```
target_link_libraries( project_game PRIVATE mylibrary )
```

## License

The code is linked with the engine, so it's under the GPL too when the game is published.
