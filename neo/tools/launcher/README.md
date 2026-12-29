# Project launcher

Creates projects, lists them and opens them. What a project is: [docs/Projects.md](../../../docs/Projects.md).

    ./build.py launcher

On Windows it's `build launcher`. The launcher is part of the editor build. This also builds the editor and the game, and offers to install or download Qt if there is none.
`--no-run` only builds it.

- **New Project** copies a template from [templates/](../../../templates) and gives the project file the new name.
- **Add Existing** adds an `.idproject` file to the list. Dropping a project folder on the window does the same.
- **Open** opens the project in the [editor](../editor/README.md). A double click or Enter does the same.
- **Play** runs the project in the engine, which is looked for next to the launcher and in the build folders beside it.
  *Settings > Choose Engine* picks another one, which the editor uses too. `Shift + Esc` opens the console. If the engine
  stops with an error, the launcher shows it. On Windows the engine does that itself.
- **Export** makes a folder with a finished game that runs without the engine or the project, see
  [below](#exporting-a-game).
- **Rename Game**, in the File menu or a project's own menu (right-click), changes the [name that players see](../../../docs/Projects.md#the-name-of-the-game).
  The files of the project and its savegames stay where they are.
- **Remove from List** never deletes any files.

## Exporting a game

The export is for the system that the launcher runs on, so build the Windows version of a game on Windows.

- **Shipping** is for players. It hides the commands and CVars that the project lists in
  [`shippingHidden`](../../../docs/Projects.md#shipping-versions), which are none by default. On Linux, the debug
  information is removed from the programs.
- **Testing** has all commands and CVars, and the `.pdb` files on Windows. `README.txt` in the export says where the log is.

Both have the console, which `Shift + Esc` opens.

The export builds what is out of date in all levels first, and stops if one of them has an error. The project's `source/` folder isn't exported. Neither are hidden files and backups in
`content/`.

The engine is under the GPL, so an export has its license and says which commit of the source it was made from. The
launcher warns if that commit isn't pushed, or if there are changes that aren't committed. The address comes from the
CMake option `ENGINE_SOURCE_URL`.

The export has the shaders of the engine and the project already compiled,
so players don't wait for that at the first start. If a shader has a mistake, the launcher shows it and exports the game
without them. The Slang compiler and the source of the shaders are in the export too, so players can change shaders. The
game then compiles the changed ones itself.

On macOS, the app has a Vulkan driver too. If the engine was built with Homebrew's `mesa`, that driver needs other Homebrew
libraries, so the game only works on your own Mac, and the launcher warns about it. To give the game to others, install
the [Vulkan SDK](https://vulkan.lunarg.com/sdk/home) 1.4.363 or newer and build the engine again. Its driver only needs
macOS 26 and Apple silicon.

On Windows, players need Microsoft's Visual C++ Redistributable. On Linux they need OpenAL Soft. The macOS
app is only signed for the computer it's built on, so macOS blocks it after downloading until it's signed and notarized
with an Apple developer account.

## How it works

| File | Purpose |
|---|---|
| `LauncherWindow` | the window with the list |
| `NewProjectDialog` | the dialog for a new project |
| `Projects` | creates projects, and keeps the list of known ones |
| `Export`, `ExportDialog` | exports a game, and the dialog for it |
| `ProjectRunner` | finds and starts the editor and the game. The editor uses it too |
| `ProjectFile` | boundary to `idProject` of the engine. Neither side sees the other's headers |

The launcher contains `idLib` and `framework/Project.cpp`, but nothing else of the engine.

`launcher --selftest <directory>` checks everything except opening and playing projects, saves pictures of the windows and
returns 0 if everything passed. The engine has to be built, and on Linux it refuses to run as root. It doesn't touch the real list of projects.
