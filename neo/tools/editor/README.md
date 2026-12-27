# Editor

The editor is a build of its own: the same engine as in the game, plus Qt and the editor's code. The game never contains
either of them. Code of the engine that only the editor needs goes behind `ID_EDITOR`, but classes have to look the same in
both builds, because they share the game library.

It opens one project, shows its assets and edits its decls. Editors for maps, GUIs, materials and more will start from
the asset browser too.

## Build and run

    ./build.py editor samples/relay

On Windows it's `build editor samples\relay`. Without a project it asks for one. The [launcher](../launcher/README.md)
opens projects in the editor too, and `./build.py launcher` builds both.

This also builds the game and the C++ code of the project, and offers to install or download Qt if there is none. Set
`QT_DIR` to use a Qt of your own, for example `C:\Qt\6.8.3\msvc2022_64`. `--no-run` only builds it.

## Asset browser

Every decl is an asset, no matter how many are in a file. Every other file is one asset. What compiling a map makes
(`.proc`, `.cm`, `.aas`) isn't shown, and neither is an engine file that the project replaces.

- The tree has the folders of the project, and those of the engine below them.
- A search looks at names and paths, in the current folder and all below it. Choosing a type does the same.
- `Alt + Left`, `Alt + Right` and `Alt + Up` go back, forward and up. `Ctrl + F` goes to the search.
- Images and materials have a picture. The preview shows it larger, and the text of decls, scripts, GUIs and maps.
- Opening a decl shows it in the decl editor. Other assets start the program that the system uses for the file, until the
  editor has its own.
- **Play** (`F5`) starts the project in the game build. The menu of a map has *Play This Map*.

The menu of an asset, or *Edit*, also has:

- **What Uses This** lists every place in decls, maps, scripts and GUIs that has the name of the asset. Comments are left out.
  The engine looks names up while the game runs, so another thing with the same name can be in the list, and a name that
  a script puts together isn't.
- **Rename** (`F2`) shows the same list and changes the checked places too. A decl's file gets the new name if it had the
  old one and nothing else is in it. A path with other folders moves the asset. The compiled files of a map move with it.
  A map that uses a renamed material or model has to be compiled again.
- **Delete** moves the file to the trash, and shows first what uses it. A decl that shares its file with others is only
  removed from the file, and that can't be undone.

Assets of the engine can't be renamed or deleted.

The editor looks for changed, new and deleted files whenever its window is activated, and with `Ctrl + R`. Changed scripts
are compiled again. If they have errors, the console shows them, and the last working decl types stay.

The console takes the commands of the engine, for example `listFields`. The ones that need a renderer, sound or a
running map don't exist or do nothing here.

## Decl editor

Double-click a decl in the browser. Every open decl has a tab, and a `*` if it isn't saved.

The form has all keys that the type can have, for types of the engine, of C++ code and of scripts. Point at a name for its
description, default and range.

- Keys that the decl sets itself have an orange name. The arrow beside them removes the key, so the default or the inherited
  value is back. *Set here* hides all others.
- An `entityDef` shows what it inherits. Its keys depend on `spawnclass` and are grouped by class.
- Fields for decls, models and files complete what you type. The left arrow takes the asset that is selected in the
  browser, and the magnifying glass shows the current one there.
- Types with blocks, like the stages of a particle, have a tree above the form to add, duplicate, move, rename and remove
  them.
- *Other keys* are the ones that no type describes. Scripts can read them from an `entityDef`.
- *Text* switches to the text of the decl. Materials only have the text, because they don't use the common format yet.

`Ctrl + N` makes a new decl in a file of its own, and *Duplicate* in the menu of a decl makes a copy. `Ctrl + S` saves,
`Ctrl + Shift + S` saves all, and *Play* saves all first. Undo works across the form and the text, also after saving.

A change only replaces that part of the text. Comments, the order of the keys and other decls in the same file stay.
Saving checks the text first, and asks if another program has changed the decl since it was opened. Saving a decl of the
engine puts a copy of its file into the project.

## Tests

`editor --selftest <directory>` changes files in a copy of the Relay sample while it's open, checks the browser, the
preview, the console, the decl editor, renaming and deleting, saves pictures and returns 0 if everything passed. On
Linux it doesn't run as root.

`editor --viewport` shows the engine's rendered view in two Qt viewports, which is what the map editor will use. With
`--selftest <directory>` it checks rendering, a Qt control, selecting, resizing, undocking and hiding.

The look is in [tools/style](../style/README.md). *View > Style Gallery* shows every control in it.

## How it works

| File | Purpose |
|---|---|
| `EditorEngine` | boundary to the engine. Neither side sees the other's headers |
| `EditorWindow` | the main window with its docks and menus |
| `AssetList` | finds all assets, and what changed since the last time |
| `AssetBrowser`, `Thumbnails`, `AssetPreview` | show them |
| `DeclDocument` | the text of an open decl, with every change to it, undo and saving |
| `DeclEditor`, `DeclForm`, `ValueEdit` | the tabs, the form for a block and the control for one value |
| `AssetReferences`, `AssetDialogs` | find what uses an asset, rename and delete it |
| `ConsolePanel` | the output of the engine and its commands |
| `EditorTest` | the self test |
| `ViewportTest`, `ViewportEngine`, `glimp_host` | the test of the rendered view, its boundary and the engine side of it. `viewporttest/` has its materials |

The engine runs without a map, a session, a window or OpenGL. It loads the game library of the project, which compiles
the scripts and registers the decl types that they add. `Editor_InitSystems()` starts the parts that every tool needs,
because `idCommon::Init()` also starts a session and opens a window. Errors of the engine never quit the editor. They
become exceptions that stop at the boundary.

The form is made from what `listFields` prints: the `FIELD` tables of the C++ types and the `[field]` descriptions in
scripts. The engine parses the text of a decl and returns where each key and block is, so the editor has no parser of its
own.

## The rendered view

- Qt owns one OpenGL context, which every viewport shares. The engine's textures and buffers don't depend on any window.
- Each viewport is a native child window (`QWindow` with `QWidget::createWindowContainer`), so the renderer draws to
  `GL_BACK` as usual. `QOpenGLWidget` would redirect it to a framebuffer object, which the renderer's
  `glDrawBuffer( GL_BACK )` and `glReadBuffer( GL_BACK )` calls don't support, and it loses its context when a dock
  is moved to another window.
- The context has to be OpenGL 2.1 without a core profile, because the renderer uses fixed functions and ARB programs.
- SDL is only used for threads and timers. Its video part is never started.

### Results

The viewport works on all three systems. A real graphics card has only been tested on macOS.

| System | Graphics | How |
|---|---|---|
| Mac with M5 Pro | Apple's driver, OpenGL 2.1 on Metal | started several times by hand with Homebrew's Qt 6.12.1: 62 fps, 5.9 ms per frame for both views, at 2x scaling |
| macOS 15, Apple silicon | Apple Software Renderer, OpenGL 2.1 | self test on GitHub's build machine |
| Ubuntu 24.04, x86-64 | Mesa 25.2 llvmpipe (software) | self test on a cloud machine, also at 2x scaling and with real mouse events |
| Windows Server 2025, x86-64 | Mesa 11.2 llvmpipe (software), which comes with Qt | self test on GitHub's build machine |

The frame rate is limited by the 16 ms timer that starts each frame.

- Apple's software renderer left out parts of the floor in some runs while it was two large triangles that passed the
  camera. The M5 Pro and Mesa didn't. It draws the floor completely now that it's made of tiles. The exact fault in that
  renderer wasn't found.
- The ring's shadow on itself has jagged edges on every system. The engine's stencil shadows start at the edges of
  triangles, so round objects show them.
- Not tested: real graphics cards on Windows and Linux, Intel Macs, Wayland, screens with different scaling, keyboard
  input, and Qt widgets on top of a viewport, which native child windows generally don't allow.

### Advice for the map editor

- Keep this design: Qt owns the windows and one shared context, viewports are native child windows, and the renderer
  only sees the host interface.
- Draw viewport overlays with the renderer, not with Qt widgets.
- OpenGL is fast enough to start with on macOS. Apple has deprecated it, so plan to replace the renderer's OpenGL code later.
  A Metal or Vulkan renderer can draw to the same kind of child window.
