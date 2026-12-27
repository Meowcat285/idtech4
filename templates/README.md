# Templates

Each folder in here is a project that the [launcher](../neo/tools/launcher/README.md) can make new projects from. It
copies the folder and changes `name` in the project file. `description` is shown in the launcher and isn't copied.

`cpp` is different: it's not a project, but the files that `./build.py addcpp` adds to one, see
[docs/Cpp.md](../docs/Cpp.md).

The others are normal projects, so they can also be run directly, for example with `./build.py run templates/basic`.

| Template | |
| --- | --- |
| `basic` | a lit room with a player in it, made only with content of the engine |

After changing the map, compile it again: `mapcompiler /path/to/templates/basic start`
