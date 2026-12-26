# Templates

Each folder in here is a project that the [launcher](../neo/tools/launcher/README.md) can make new projects from. It
copies the folder and changes `name` in the project file. `description` is shown in the launcher and isn't copied.

They are normal projects, so they can also be run directly, for example with `./build.py run templates/basic`.

| Template | |
| --- | --- |
| `basic` | a lit room with a player in it, made only with content of the engine |

After changing the map, compile it again: `dhewm3 +set fs_project /path/to/templates/basic +dmap start +quit`
