# Editor

The editor is a build of its own: the same engine as in the game, plus Qt and the editor's code. The game never contains
either of them. Code of the engine that only the editor needs goes behind `ID_EDITOR`, but classes have to look the same in
both builds, because they share the game library.

It opens one project, shows its assets, and edits its decls and levels. Editors for GUIs, materials and more will start
from the asset browser too.

## Build and run

    ./build.py editor samples/relay

On Windows it's `build editor samples\relay`. Without a project it asks for one. The [launcher](../launcher/README.md)
opens projects in the editor too, and `./build.py launcher` builds both.

This also builds the game and the C++ code of the project, and offers to install or download Qt if there is none. Set
`QT_DIR` to use a Qt of your own, for example `C:\Qt\6.8.3\msvc2022_64`. `--no-run` only builds it.

## Asset browser

Every decl is an asset, no matter how many are in a file. Every other file is one asset. What compiling a map makes
(`.cm`, `.nav_*`) isn't shown, and neither is an engine file that the project replaces.

- The tree has the folders of the project, and those of the engine below them.
- A search looks at names and paths, in the current folder and all below it. Choosing a type does the same.
- `Alt + Left`, `Alt + Right` and `Alt + Up` go back, forward and up. `Ctrl + F` goes to the search.
- Images and materials have a picture. The preview shows it larger, and the text of decls, scripts, GUIs and maps.
- Opening a decl shows it in the decl editor, or in an editor of its own for [tables](#table-editor). Levels and prefabs open
  in the [map editor](#map-editor), and *Open as Text* in their menu starts the program that the system uses for the
  file. Other assets start that program too, until the editor has its own.
- **Play** (`F5`) starts the project in the game build. The menu of a map has *Play This Map*. The game also gets the changes
  that aren't saved yet, but the files of the project stay as they are.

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

The editor looks for changed, new and deleted files whenever one of its windows is activated, and with `Ctrl + R`. Changed scripts
are compiled again. If they have errors, the console shows them, and the last working decl types stay.

## Console

The console takes the commands of the engine, for example `listFields`. The ones that need a renderer, sound or a
running map don't exist or do nothing here.

- `Tab` completes a command, a cvar or an argument, for example the file for `exec`. If there are several matches, it lists
  them with their values and descriptions. `Tab` again or the arrow keys go through them, and `Enter` runs the line.
- The buttons beside the line clear the console, open its settings and search it. The settings are *Wrap Lines* and
  *Auto Scroll*, which follows new text as long as the end is visible.
- The search finds commands and cvars by words in their names and descriptions, and the box beside it leaves only commands
  or cvars of one type, like *Bool CVars*. It shows the value, the default and the range of a cvar. Values that aren't the
  default are orange. `Enter` or a double-click puts the name into the console.

## Decl editor

Double-click a decl in the browser. Every open decl has a tab, and a `*` if it isn't saved.

The toolbar opens a decl from a list or one of the last ones, saves, shows the decl in the asset browser, and undoes and redoes. The small arrows
beside undo and redo list all steps. While the lock is closed, every decl opens in a new tab. Click it, and the next decl takes
the place of the one in front.

The form has all keys that the type can have, for types of the engine, of C++ code and of scripts. Point at a name for its
description, key, type, default and range. The line at the bottom shows the key and the path of the selected property.

- What the decl sets itself is orange. *Revert to Default* in the menu of a property (right-click) removes the key, so the
  default or the inherited value is back.
- The same menu applies the asset that is selected in the browser, shows the current one there or in the file manager, copies,
  and adds the property to the favorites. Favorites have a heart and are at the top for every decl of that type.
- The search finds properties that have all of its words in their name, key or description.
- The button beside it sorts by name, only shows favorites or what is set in the decl, changes the size of the text, and folds
  or unfolds everything. *Programmer-Friendly Names* shows `source_radius` instead of *Source Radius*. *Entity Setup Parameters*
  shows the `editor_` keys, which are for the editor and not for the game. *Automatically Expand to Show Changes* unfolds
  what a decl sets itself when it's opened.
- An `entityDef` shows what it inherits. Its keys depend on the class and are grouped by it. Click the name of a group or of a
  list to fold it.
- Clicking *Class* (`spawnclass`) opens a list of all classes that an entity can have, from the engine, the C++ code of the
  project and its scripts. The search also finds the classes that inherit from one. A class that doesn't exist is red.
- Flags have a list with a checkbox for each one, and *Check all* and *Uncheck all*. It stays open until you click somewhere else.
- Fields for decls, models and files complete what you type. *...* opens an asset browser with only what fits. The buttons after
  it show the current asset in the main browser and clear the field (the eraser). An asset can also be dragged from the browser to a field
  that it fits.
- *Inherit* has a pencil that opens the parent. After a change it asks whether to take all properties from the new parent, which
  removes what the decl sets itself. A decl can't inherit from itself, also not through others.
- `Ctrl` and `Shift` select several properties. `Ctrl + C`, `Ctrl + V` or the menu copy them to another place or decl. Items of a
  list are added to the list there, and others replace the value. It asks first if the type is a different one. `Delete`
  reverts the selected property or removes the selected items.
- A list shows how many items it has, and `+` adds one. Click the name of an item to select it, and
  drag it by its name to move it. The cross beside the selected one, or beside the one under the mouse, removes it, and its menu inserts and duplicates. `Shift` and `Ctrl` select several items, which are moved, duplicated and removed together.
  `Ctrl` and a click on the number of items change it.
- Types with blocks, like the stages of a particle, have a tree above the form to add, duplicate, move, rename and remove them.
  The form shows the properties of the selected block. Drag blocks to move them. `Ctrl` and `Shift` select several, and the
  menu (right-click) also copies and pastes them. The search only looks into the selected block.
- *Other keys* are the ones that no type describes, so they keep their names as they are. Scripts can read them from an `entityDef`.
- *Text* switches to the text of the decl. Materials only have the text, because they don't use the common format yet.

`Ctrl + N`, or a right-click beside the assets in the browser, makes a new decl in a file of its own. The type is chosen
from a list like the one of classes, and its search also looks at the descriptions. Types from scripts have the description of
[their class](../../../docs/Scripting.md#decl-types). The file is in the open folder, or in the usual one of the type if no folder is
open. *Duplicate* in the menu of a decl makes a copy. `Ctrl + S` saves,
`Ctrl + Shift + S` saves all, and *Play* saves all first. Undo works across the form and the text, also after saving.

A change only replaces that part of the text. Comments, the order of the keys and other decls in the same file stay.
Saving checks the text first, and asks if another program has changed the decl since it was opened. Saving a decl of the
engine puts a copy of its file into the project.

## Table editor

Double-click a [table](../../../docs/Decls.md#tables). It gets a tab beside the asset browser, with its properties on the left
and the curve on the right.

- Double-click to add a point. Close to the curve it goes on it, so the curve stays the same.
- Drag a point to move it. It stays between the points beside it and in the range. `Ctrl` puts it on the grid, and `Escape`
  cancels it.
- Selected points are red and show their place. *Selection* has fields to type it. `Ctrl` or `Shift` and a click select several
  points, and so does dragging a box around them. `Ctrl + A` selects all.
- `Delete`, or *Remove Point* in the menu (right-click), removes the selected points.
- The lines that follow the mouse show the value of the curve at that place, with the numbers at the axes.
- The wheel zooms, with `Ctrl` only up and down and with `Shift` only sideways. Drag with the middle button to move the view.
  `F` shows everything again.
- Thin blue lines are the parts of the range before the first and after the last point.

The first point of a new table also sets the range to 0 to 1 in both directions, which can be changed on the left. Undo,
saving and *Save All* work like in the decl editor. *Open in Decl Editor* in the asset's menu shows the text of a table.

## Map editor

Double-click a level or a prefab. It opens in a window of its own with a 3D view, and the buttons on the right add views
from the top, the front and the side. The window remembers its size and place, which can be on another monitor. Undo,
saving and *Play* (`F5`) in its menus are for that level. *Play from Camera* (`Shift + F5`) starts where the 3D view is, or
at the player start if there is no floor below it or no room for the player.

It creates, moves and deletes what is in a level, and changes its properties, its [meshes](#mesh-tools) and the
[materials on them](#materials-on-faces).

| Keys and mouse | What they do |
|---|---|
| `1` to `5`, `Space` | select corners, edges, faces, meshes or objects (entities and prefabs). `Space` goes to the next one |
| Click, drag a rectangle | select. `Shift` adds and `Ctrl` removes |
| `Alt` and click | select what is behind the current one |
| `Ctrl + A`, `Escape` | select all, or nothing |
| Double-click an edge | select the whole loop of edges |
| Drag the selection or its arrows | move it. `Escape` cancels it while the button is down |
| Arrow keys, `Page Up`, `Page Down` | move the selection by one step of the grid |
| `[`, `]` | make the grid smaller or larger |
| `F` | show the selection |
| `O` | inside a prefab, change only this copy or all of them |
| `T` | show special materials in the view that was clicked last, or hide them |
| `Alt + 2` to `Alt + 8` | choose what the 3D view shows, see [View modes](#view-modes) |
| `H`, `Shift + H` | hide the selection, or show everything that is hidden |
| `B` | create something, or stop that |
| `Enter`, `Escape` | finish what is being created, or cancel it |
| `Delete` | delete what is selected. With corners or edges, the faces at them are deleted |
| `W`, `R`, `E` | drag the handles to [move, turn or scale](#turn-scale-mirror-and-clip) the selection |
| `C` | the clip tool. Again changes which side stays, `Enter` cuts and `Escape` cancels |
| `X`, `Shift + T` | [paint faces](#materials-on-faces), or put the material on the selected ones |
| `Shift` and drag | [extrude](#mesh-tools) the selected faces or edges |
| `L`, `J`, `P`, `V`, `M`, `S`, `Shift + Delete` | the other [mesh tools](#mesh-tools) |
| `Ctrl + D` | duplicate them. The copies are selected and still in the same place, so move them away |
| `Ctrl + C`, `X`, `V` | copy, cut and paste them, also from one level to another |
| `Shift + F` | turn the faces of meshes around, so that a box becomes a room |
| Right button in the 3D view | look around, and fly with `W`, `A`, `S`, `D`, `Q` and `E`. `Shift` is faster, and the wheel changes the speed |
| Middle or right button in the other views | move the view. The wheel zooms |

- In the views from the top, the front and the side, a click on a corner or an edge also takes the ones right behind it.
- Double-click a prefab to [change what is in it](#the-tree-and-prefabs). The rest of the level turns gray and can't be
  selected. `Escape` without a selection, or a click on the name of the level in the line below the toolbar, goes back.
- With whole meshes or objects selected, the handles around them change their size.
- *Snap* turns the grid off for moving. *Lighting* switches between the lights of the level and one at the camera.
- Saving writes the level and the prefabs that were changed. Only the lines of what was moved are different then. Comments,
  the order and the spacing of everything else stay. If something in a changed file has no id yet, it gets one.
- If another program has changed a file, the level shows it right away, or asks when it's saved if it has unsaved changes.
- Without Vulkan there is no 3D view, but the others work.
- The command [`stat`](../../../Configuration.md#debug-overlay) works in the 3D view, for example `stat fps` or `stat gpu`.
  Enter it in the console. The view is usually only drawn when something changes, but while numbers are shown it's drawn all
  the time, at most as often as the display shows. So the frame rate is that of the editor's view, not of the game. If
  several levels are open, it counts the frames of all of them.

### View modes

The menu at the name of the 3D view also changes how it draws the level. The modes and their keys are like those of the Unreal
Engine, and the name of the view says which one is on.

| Mode | Shortcut | Shows |
|---|---|---|
| Lit | `Alt + 4` | the normal picture |
| Unlit | `Alt + 3` | the colors of the materials and what glows, without lights |
| Wireframe | `Alt + 2` | the edges of all triangles, also through walls. Animated models are orange |
| Detail Lighting | `Alt + 5` | the lights on gray materials that keep their bumps and roughness |
| Lighting Only | `Alt + 6` | the lights on gray materials without bumps |
| Reflections | | everything as a mirror, which shows what the probes have captured |
| Light Complexity | `Alt + 7` | how many lights reach each place, with a legend for the colors |
| Overdraw | `Alt + 8` | how often each pixel is drawn, without the lights |
| Base Color, Roughness, Metallic, Ambient Occlusion, Emissive | | one value of the materials |
| World Normal, Depth | | where surfaces face, and how far away they are |

Overdraw is for finding expensive effects. Solid surfaces always count once, because what is hidden behind them is skipped, so
a level without glass, smoke and the like is one dark blue. Every see-through layer adds to that.

Light Complexity counts the level's own lights, even while the view uses the light at the camera. The modes that only show
solid surfaces leave out images that don't react to lights, and with them special materials.

The game has the same modes: the command `viewMode` lists them, see
[Configuration](../../../Configuration.md#view-modes). In the editor's console, it changes all 3D views that are set to Lit.

### Mesh tools

Select corners, edges or faces (`1` to `3`), and the panel on the right shows the tools for them.

To extrude faces, hold `Shift` and drag them. In the 3D view they move straight out, and their arrows move them in another
direction. The edges at an opening can be extruded with their arrows.

| Tool | Key | What it does |
|---|---|---|
| Bevel | `L` | cuts off the selected edges. *Bevel Width* is how far it goes into the faces, and with more *Bevel Steps* the edge gets round |
| Bridge | `J` | connects two faces of a mesh with a tunnel, or two rows of open edges with faces |
| Fill | `P` | closes the opening that an edge is at |
| Connect | `V` | cuts faces between two selected corners, or between the middles of selected edges |
| Merge | `M` | makes one corner of the selected ones, or of each selected edge |
| Dissolve | `Shift + Delete` | removes corners or edges, or the edges between selected faces, and keeps the surface |
| Smooth | `S` | makes the light on an edge soft, or hard again. With faces, edges with a smaller angle than *Smooth Angle* get soft, and the others hard |

- If a tool would leave a gap, a face without an area or an edge with more than two faces, nothing changes and the line at
  the bottom says why.
- All of these end the settings of a [shape](#properties). Undo brings them back.
- Volumes have to stay convex, so these tools don't work on them.
- Meshes can't be different in one copy of a prefab. Press `O` inside the prefab to change all copies.

### Finding problems

*Check* in the toolbar lists problems below the views, and looks again after each change. A click on one goes there and
selects the corners, edges or faces that it's about. If it's in a prefab, that is entered.

| Problem | |
|---|---|
| No `info_player_start` | the level can't be played |
| Faces without an area | they aren't drawn |
| Faces that look to opposite sides | one of the two at an edge is turned around. `Shift + F` turns a whole mesh |
| More than two faces at an edge | the mesh has no clear inside |
| Faces that aren't flat | they are drawn as triangles, which can have a crease in the wrong direction. *Connect* (`V`) chooses it |
| Missing materials | |
| Corners that miss another mesh | by less than 0.25 units, so there is a small gap |
| Corners in the middle of an open edge | single pixels of a gap can show. A corner in the other mesh at the same place avoids it |
| Open edges | often on purpose, as at the edge of a floor. A mesh with open edges isn't solid |

The two about corners only look at open edges, because behind the others is always another face. What is wrong in a prefab is
listed for its first copy.

### Materials on faces

Select faces (`3`), choose a material in the panel on the right and press *Apply* or `Shift + T`. *Take from Face* chooses the
one that a face already has. You can also drag a material from the asset browser into a view: with corners, edges or faces it
goes onto the face under the mouse, and with meshes or objects onto the whole mesh.

*Paint* (`X`) puts the material on every face you click, whatever is selected. `Escape` ends it.

| Click with | What it does |
|---|---|
| nothing | paints the face, and leaves its texture where it is |
| `Shift` | paints the whole mesh |
| `Alt` | paints the face, and continues the texture of the last face you painted or picked, also around corners and on another mesh |
| `Ctrl` (`Cmd` on a Mac) | picks the material of the face |

With faces selected, the panel also says how the texture lies on the first one, and changes it on all of them:

- *Width* and *Height* are how many units the texture covers before it repeats. The offsets are in units too.
- *Align to World* is what new faces have. Textures of meshes beside each other line up then, but they get stretched on slopes.
- *Align to Face* puts the texture on straight, without stretching it, from the upper left corner of the face.
- *Fit* puts it once onto each face.
- *Continue* starts at the face you selected first, and goes on over the edges to the other ones, for example along a pipe.

Textures move and turn with their mesh. Moving single corners or faces doesn't stretch them. Changing a single face ends the
settings of a [shape](#properties), but a new material for the whole mesh doesn't. The material of a volume is in its properties.

### Turn, scale, mirror and clip

The menu beside the modes sets what the handles of the selection do, and `W`, `R` and `E` do the same.

- **Rotate** (`R`): drag one of the circles. Each 2D view only has the one that turns things in that view. With *Snap*, it
  goes in steps of 15 degrees. A single entity or prefab turns around its origin, everything else around the middle.
- **Scale** (`E`): for corners, edges and faces. The arms change one axis, and the middle all of them. With *Snap*, the longest
  side of the result fits the grid. Whole meshes and volumes have handles at their sides instead.
- **Mirror**: in the same menu, for whole meshes and volumes. It keeps their place, so duplicate them first (`Ctrl + D`) if you
  want both.

The clip tool (`C`) cuts along a straight line. Drag the line in a 2D view, move its ends if you need to, and press `Enter`:

- **Whole meshes and volumes** are divided in two, and get new faces where they were cut. Press `C` again to keep only the left
  or the right side of the line. Arrows point at what stays.
- **Faces** are only cut, and the rest of their mesh stays as it is.
- The cut goes on past both ends of the line. Selected meshes that it doesn't cross stay as they are.

A mesh that is already open stays open where the cut goes through its opening.

### Special materials

Clips, triggers, `nodraw` and the materials of volumes aren't drawn in the game. The name of each view opens a menu with a
switch that shows them, and `T` does the same. The 3D view draws their editor images, which have the name of most materials
on them. The other views fill them with the color of that image. While they are shown in the 3D view, a click selects them,
and `Alt` and click what is behind them. From inside a volume you don't see its sides. Models from files aren't included.

### Collision and navigation

The same menus have *Collision* and *Navigation*, with one entry for each [size of characters](../../../docs/Navigation.md).
Both are made like in the game, also from changes that aren't saved, and follow shortly after each change.

- **Collision** shows what things collide with. Solid is blue, clips that stop players are purple, and those that only stop
  monsters are orange. Yellow is for the rest, like clips for moving objects. Doors and platforms are where they start.
- **Navigation** shows the floors that characters can walk on in green.

### Lights

A selected light shows how far it shines, and has handles for its keys. While you drag one, the 3D view shows the new light
and the line at the bottom the new value.

- **Radius**: the handles on its outline.
- **Cone of a `light_spot`**: the outer handles are for `outer_angle`, and the ones closer to the light for `inner_angle`.
- **Size of a `light_rect`, `light_capsule` or `light_volume`**: the handles at its sides. The middle stays where it is.
- **Direction**: the arrow. In the 3D view, drag it to the place that the light should shine at. The other views turn the light
  in steps of 5 degrees, or freely without *Snap*. If a light points away from you there, the arrow is at its side.

The other keys, like `brightness`, are in the [properties](#properties). [Lights](../../../docs/Lights.md) explains all of them.

### The tree and prefabs

The tree on the right lists everything in the level, including what is inside its prefabs. A click selects, `F2` renames, and
the right button has everything else. The buttons in each row hide something or lock it, so that it can't be selected. Only
the editor knows about both, and they are forgotten when the level is closed.

To change what is in a prefab, enter it with a double-click. While you are inside, all views have a colored outline with the
name of the prefab, and `Escape` leaves it again. There are two modes, and `O` switches between them:

- **Override** (orange) changes only the copy that you entered. Every prefab starts with this one, so that you don't change all
  copies by accident. You can move its entities and models, and change their properties. They need a name for that, and so does
  the prefab. Meshes can't be different in one copy, and nothing can be added or deleted. The level stores this as an
  [override](../../../docs/Levels.md#placing-prefabs). The tree shows changed things in orange, and *Reset Changes* makes them
  like the prefab again.
- **Edit** (blue) changes the prefab, and with it every copy. The outline says how many this level has.

More about prefabs:

- **Red** prefabs have a file that can't be read, or change something that isn't in the file anymore. These changes stay
  until you reset them, because the entity may come back.
- *Make Prefab* (`+`) moves the selection to a file of its own, and puts a prefab in its place. The file is written when you
  save the level.
- *Replace with Its Contents* does the opposite for one copy, including what it changes.
- Keys that name an entity change with it in both cases. Scripts don't.
- Prefabs that scripts can switch have a purple box in the views. They are drawn separately from the level, so many of them
  make it slower.

### Creating something

Press `B`, choose a shape on the right, and drag a box in any view. In the 3D view, keep the button down for the floor of the
box, then pull its top up with the arrow. The handles and the numbers on the right still change it. `Enter` creates it, and
the next box you drag uses the same settings.

- **Meshes** are the visible geometry. There are boxes, ramps, cylinders, cones, spheres, arches, stairs, spiral stairs and
  pipes, and a project can [add shapes with scripts](../../../docs/Scripting.md#shapes-for-the-map-editor).
- **Volumes** are invisible, and their material decides what they do, for example water. They have to be convex, so an arch
  can't be one.
- **Entities** that need a volume, like triggers, get the box you drag. For others, click where they should be.

You can also drag a prefab, a model or an entityDef from the asset browser into a view.

### Properties

The panel on the right shows the properties of the selected mesh, entity, model, volume or prefab, with the same form as the
decl editor.

- A mesh keeps the settings of its shape, so you can still give a cylinder more sides after you moved it. Moving single
  corners, edges or faces ends that, because the settings don't fit the mesh anymore. Undo brings them back.
- When the script of a shape changes, its meshes in the level stay as they are. *Rebuild All Shapes* makes them again.
- If you rename an entity, the keys in the same file that name it change too. Scripts don't.
- Keys that name another entity have a button to pick it: click on it in a view. Arrows in the views show these connections.
- *Switchable* is for placed prefabs that scripts [enable and disable](../../../docs/Levels.md#enabling-and-disabling).

## Tests

`editor --selftest <directory>` changes files in a copy of the Relay sample while it's open, checks the browser, the
preview, the console, the decl editor, the table editor, the map editor, renaming and deleting, saves pictures and returns 0 if everything passed. On
Linux it doesn't run as root.

`editor --viewport` shows the engine's rendered view in two Qt viewports. With
`--selftest <directory>` it checks rendering, a Qt control, selecting, resizing, undocking and hiding.

The look is in [tools/style](../style/README.md). *View > Style Gallery* shows every control in it.

## How it works

| File | Purpose |
|---|---|
| `EditorEngine` | boundary to the engine. Neither side sees the other's headers |
| `EditorWindow` | the main window with its docks and menus |
| `AssetList` | finds all assets, and what changed since the last time |
| `AssetBrowser`, `Thumbnails`, `AssetPreview` | show them |
| `AssetPicker` | the browser in a dialog, to choose an asset for a value |
| `DeclDocument` | the text of an open decl, with every change to it, undo and saving |
| `DeclEditor`, `BlockTree`, `DeclForm`, `ValueEdit` | the tabs, the tree of blocks, the form for one of them, and the control for one value |
| `PickBox`, `ListPopup` | choose a class or a decl type from a list with a search |
| `TableEditor`, `CurveView` | the table editor, and its graph, which other editors can use for their curves too |
| `AssetWindow` | a window of its own for one asset, with its own menus. Larger editors get one by having a `WindowType()` |
| `LevelEditor`, `LevelView` | the map editor, and its views with everything that the mouse and the keys do in them |
| `LevelTree` | the tree of everything in a level |
| `LevelPanel` | the create tool's panel and the one with the properties |
| `LevelCheckPanel` | the list of problems below the views |
| `LevelEngine`, `LevelSelect`, `LevelCreate`, `LevelPrefabs`, `LevelLights`, `LevelMesh`, `LevelTransform`, `LevelClip`, `LevelTexture`, `LevelCheck`, `LevelLayers` | the engine side of it: reading and drawing a level, selecting and moving, everything that adds or changes blocks, what is done with whole prefabs, the handles of lights, extruding and the mesh tools, turning, scaling and mirroring, the clip tool, materials on faces, finding problems, and showing collision and navigation |
| `MeshTools` | what the mesh tools do to a single mesh |
| `EngineWindow` | a window inside of a Qt window that the engine draws to |
| `AssetReferences`, `AssetDialogs` | find what uses an asset, rename and delete it |
| `ConsolePanel`, `CommandSearch` | the output of the engine, its commands, and the search for them |
| `EditorTest` | the self test |
| `ViewportTest`, `ViewportEngine`, `glimp_host` | the test of the rendered view, its boundary and the engine side of it. `viewporttest/` has its materials |

The engine runs without a map, a session, a window or a graphics card. It loads the game library of the project, which compiles
the scripts and registers the decl types that they add. `Editor_InitSystems()` starts the parts that every tool needs,
because `idCommon::Init()` also starts a session and opens a window. Errors of the engine never quit the editor. They
become exceptions that stop at the boundary.

The form is made from what `listFields` prints: the `FIELD` tables of the C++ types and the `[field]` descriptions in
scripts. The engine parses the text of a decl and returns where each key and block is, so the editor has no parser of its
own.

An open level is the text of its files, and every change is a change to that text. The engine reads the changed file again
after each one and keeps the objects that are the same, so undo only has to put the old text back.

## The rendered view

- The engine starts one graphics device without a window, and all viewports share it. Each viewport adds its own window
  with `idViewportEngine::AddWindow` and removes it before Qt destroys it, which also happens when a dock moves.
- Each viewport is a native child window (`QWindow` with `QWidget::createWindowContainer`). The engine draws a picture of
  the same size and copies it there.
- It uses Vulkan. `--validation` reports wrong use of it.
- On macOS, views are only drawn by a timer and never in the expose event. That one comes in the middle of a Core
  Animation transaction, where a driver that waits for an image stops the whole program.
- SDL is only used for threads and timers. Its video part is never started.

### Where it was tested

| System | Graphics | How |
|---|---|---|
| Ubuntu 24.04, x86-64 | Vulkan with Mesa's llvmpipe (software) | self test on a cloud machine and on GitHub's |
| Windows Server 2025, x86-64 | Vulkan with SwiftShader (software) | self test on GitHub's build machine |

It hasn't run on a real graphics card or on a Mac yet. GitHub's Macs have no Vulkan, so there the self test only checks
that the viewport ends with an error.
