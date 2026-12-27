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
engine.

## What the code can do

It's the same as adding files to `neo/game/`, and can use everything in there.

- **Entity types:** a class that inherits from `idEntity` or another entity class. Scripts get a class with the same
  name, so they can use it, inherit from it and replace its functions.
- **Functions for scripts:** each event of the class is a script function with an upper case first letter.
- **Keys:** `FIELD_TABLE` describes the keys that the entity definition and the map can set, for editors and `listFields`.
- **Commands and CVars:** a static `idCommand` or `idCVar` works in any file, see `neo/game/gamesys/SysCmds.h`.
- **Frame commands:** a static `idFrameCommand` adds something that animations can do, see `neo/game/anim/FrameCommand.h`.

`Save` and `Restore` have to handle every variable that should survive in a savegame. Scripts don't need that.

The files of the framework belong to the engine. If a project needs a change in one, inherit from the class or change the
engine itself.

## More libraries

If there is a file `source/project.cmake`, CMake includes it. It can change the target `project_game`:

```
target_link_libraries( project_game PRIVATE mylibrary )
```

## License

The code is linked with the engine, so it's under the GPL too when the game is published.
