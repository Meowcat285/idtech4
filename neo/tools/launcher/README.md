# Project launcher

Creates projects, lists them and opens them. What a project is: [docs/Projects.md](../../../docs/Projects.md).

    ./build.py launcher

On Windows it's `build launcher`. The launcher is part of the editor build. This also builds the game, and offers to install or download Qt if there is none.
`--no-run` only builds it.

- **New Project** copies a template from [templates/](../../../templates) and gives the project file the new name.
- **Add Existing** adds an `.idproject` file to the list. Dropping a project folder on the window does the same.
- **Open** runs the project in the engine, which is looked for next to the launcher and in the build folders beside it.
  *Settings > Choose Engine* picks another one. If the engine stops with an error, the launcher shows it. On Windows the
  engine does that itself.
- **Remove from List** never deletes any files.

## How it works

| File | Purpose |
|---|---|
| `LauncherWindow` | the window with the list |
| `NewProjectDialog` | the dialog for a new project |
| `Projects` | creates projects, and keeps the list of known ones |
| `ProjectRunner` | finds and starts the program that opens projects. This is what changes when there is an editor |
| `ProjectFile` | boundary to `idProject` of the engine. Neither side sees the other's headers |

The launcher contains `idLib` and `framework/Project.cpp`, but nothing else of the engine.

`launcher --selftest <directory>` checks everything except starting the engine, saves pictures of the windows and
returns 0 if everything passed. It doesn't touch the real list of projects.
