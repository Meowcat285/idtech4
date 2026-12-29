# Configuration

The engine is configured with console variables (CVars). This page covers the settings menu, the console, gamepads and
the most useful CVars. Settings are saved in the [save folder of the project](./docs/Projects.md#where-files-come-from).

To change a CVar, enter its name and a value in the [console](#the-console), for example `r_fullscreen 0`. A name without
a value shows the current value, the default and a short description. You can also set CVars when starting the engine:

`./build.py run samples/relay -- +set r_fullscreen 0`

Starting the engine with `-h` lists some useful arguments.

## Settings menu

Press `F10` to open the settings menu. It has options for controls, video, audio and the game, and works with mouse,
keyboard and gamepad. In single player the game pauses but stays visible, so you can see the effect of video options
like brightness right away.

If `F10` is bound to something else, enter `settingsMenu` in the console. The *Control Bindings* tab lets you put the
menu on another key. You can bind several keys to the same command there.

With a gamepad, move with the DPad, select with `A` and go back with `B`. The *Control Bindings* tab has more help. For
everything else that keyboard and gamepad can do in this menu, see the
[control sheets of Dear ImGui](https://www.dearimgui.com/controls_sheets/), the library it's made with. Builds without
Dear ImGui don't have the settings menu.

## The console

`Shift + Esc` opens and closes the console. On most keyboards the key left of `1` does too. To use that key for
something else, set `in_ignoreConsoleKey 1`.

`Ctrl + V` pastes text, and so do `Shift + Insert` and, on a Mac, `Cmd + V`. Several lines become one with a `;` between
the commands, and all of them run when you press Enter.

ModWiki has lists of the [CVars](https://modwiki.dhewm3.org/CVars_%28Doom_3%29) and
[commands](https://modwiki.dhewm3.org/Commands_%28Doom_3%29) of _Doom 3_. Most of those that aren't about its gameplay
still exist here.

## Debug overlay

The command `stat` shows numbers at the top right of the screen. `stat fps` shows the frame rate, and the same command
again hides it. Several groups can be shown at once, also with one command, like `stat fps gpu`. `stat none` hides all of
them, and `stat` without a name lists what there is:

| Group | |
| --- | --- |
| `fps` | frames per second, with the average, shortest and longest frame time |
| `unit` | how long a frame takes on the CPU and the graphics card, and what limits the frame rate |
| `unitGraph` | the same as a graph of the last frames |
| `cpu`, `gpu` | how long each part of the CPU's work and each pass of the renderer takes |
| `sceneRendering` | what is drawn: views, surfaces, draw calls, triangles, models and lights |
| `sceneUpdate` | models and lights that changed, and what the renderer had to do for them |
| `occlusion` | what the occlusion culling skipped, and how long that took |
| `shadowCache` | how many lights use shadow maps that were kept from earlier pictures, and how full their image is |
| `memory`, `renderMemory`, `vertexCache` | memory of the engine and of the renderer |
| `net` | network traffic and delay. A dedicated server prints it to the console |
| `sounds` | the sounds that are playing |
| `tics` | how often the game is updated per frame |
| `view`, `camera` | position and angles of the view, and the frame of an animated camera |

A game can add groups of its own, in [scripts](docs/Scripting.md#watching-values) and in
[C++](docs/Cpp.md#showing-values).

The windows never take the mouse or the keyboard. The CVar `com_stats` holds the names of the groups that are shown. It's
saved, so they are still there after a restart, and it can be set when starting the engine: `+set com_stats "fps unit"`.

The 3D view of the [level editor](neo/tools/editor/README.md#map-editor) shows them too, except for what comes from a
running game.

Builds without Dear ImGui show the same numbers as plain text, without the graph.

## View modes

`viewMode <name>` changes what the game draws, like the command of the same name in the Unreal Engine, and `viewMode lit` is the
normal picture again. Without a name it lists the modes: `unlit`, `wireframe`, `detailLighting`, `lightingOnly`, `reflections`,
`lightComplexity`, `overdraw`, `baseColor`, `roughness`, `metallic`, `occlusion`, `emissive`, `worldNormal` and `depth`. What they
show is in the [editor's documentation](neo/tools/editor/README.md#view-modes), which has them in the menu of its 3D view.

`r_viewMode` has the current one. It isn't saved, and like other cheats it doesn't work in multiplayer unless the server
allows it.

## Profiler

`stat unit unitGraph cpu gpu` shows everything about where the time of a frame goes, in one window. Each of the four also
works alone.

- *Limited by* is what would have to be faster for more frames per second: the graphics card, the CPU, the display or
  `com_engineHz`.
- The graph has a gray bar for each of the last 240 frames. The blue line is the CPU without waiting, and the orange line
  is the graphics card.
- *Graphics card* lists the passes of the renderer. *Shadow maps* is only for drawing them, and reading them for soft
  shadows counts as *Lights and their shadows*. For rects and capsules, most of that is in *Half size soft shadows*
  instead, unless `r_halfSizeSoftShadows` is `0`.
- *CPU* lists the work of the main thread. Sound and other threads aren't included.
- *CPU waits* is time in which the main thread had nothing to do. *Present* can include waiting for the display.

The first number of a row is the average of the last half second, and *highest* is the slowest of the 240 frames. Rows
that are always shorter than 0.05 ms are left out.

The passes can't overlap while they are measured, so a frame can take a little longer while one of the four is shown. If
the graphics driver can't measure times, only the CPU is shown.

## Gamepads

Every gamepad that SDL3 supports works, including those for Xbox, PlayStation 3 to 5 and Nintendo Switch.

There are no gamepad bindings by default. Either load the ones in [`base/gamepad.cfg`](./base/gamepad.cfg) by entering
`exec gamepad.cfg` in the console, or make your own in the *Control Bindings* tab of the settings menu. To look around
with a stick, bind its directions to *Turn Left*, *Turn Right*, *Look Up* and *Look Down*. To move with one, bind them
to *Forward*, *Backpedal*, *Move Left* and *Move Right*.

- `Start` (`+` on Nintendo gamepads, `Options` on PlayStation 4 and 5) works like the Escape key and can't be bound.
  The Home button can't be used at all, because it opens Steam if that is running.
- In menus, both sticks move the cursor. The lower and the upper face button act like the left mouse button, and so
  does the button for *attack*.
- Several gamepads at once all act as the same one.

| CVar | Default | |
| --- | --- | --- |
| `in_useGamepad` | `1` | `0` turns gamepads off |
| `joy_gamepadLayout` | `-1` | names of the buttons. `-1`: detect, `0`: Xbox, `1`: Nintendo, `2`: PlayStation 4 and 5, `3`: PlayStation 2 and 3. With several gamepads, the last one found decides |
| `joy_deadZone` | `0.25` | how far a stick has to move before it counts, `1.0` is all the way. Increase it if you move without touching the stick |
| `joy_triggerThreshold` | `0.05` | the same for triggers |
| `joy_pitchSpeed` | `130` | speed of looking up and down with the stick all the way |
| `joy_yawSpeed` | `240` | the same for turning left and right |
| `joy_invertLook` | `0` | `1` inverts looking up and down. Binding the directions the other way around does the same |
| `joy_gammaLook` | `1` | how the speed grows between the center and the edge. `1`: log curve, `0`: power curve |
| `joy_powerScale` | `2` | exponent of the power curve |
| `joy_dampenLook` | `1` | limits how quickly looking around speeds up, by `joy_deltaPerMSLook` |

### Bindings in gamepad.cfg

| Button | Command | |
| --- | --- | --- |
| Left stick | `_forward`, `_back`, `_moveLeft`, `_moveRight` | move |
| Right stick | `_lookUp`, `_lookDown`, `_left`, `_right` | look around |
| Press left stick | `_speed` | run |
| Press right stick | `_moveDown` | crouch |
| `A` (Nintendo: `B`, PlayStation: `Cross`) | `_moveUp` | jump |
| Right trigger | `_attack` | attack |
| `X` (Nintendo: `Y`, PlayStation: `Square`) | `_impulse13` | up to the project |
| Left trigger | `_impulse11` | up to the project |
| Left shoulder | `_impulse15` | up to the project |
| Right shoulder | `_impulse14` | up to the project |
| DPad up, down, left, right | `_impulse5`, `_impulse8`, `_impulse9`, `_impulse0` | up to the project |
| `Back` (Nintendo: `-`, PlayStation: `Select` or `Share`) | `_impulse19` | up to the project |

The commands named `_impulse` do nothing until the script object of the project's player has a function for them, for
example `impulse_13`. The exceptions are `_impulse18`, which centers the view, and `_impulse40`, which uses a vehicle.

### Names of the buttons

Configs and the `bind` command use these names:

<details><summary>List of names</summary>

* `"JOY_BTN_SOUTH"` - `A` button on Xbox-style gamepads, `B` on Nintendo-style gamepads or `Cross` on PlayStation-style gamepads 
* `"JOY_BTN_EAST"` - `B` (Xbox), `A` (Nintendo), `Circle` (PlayStation)
* `"JOY_BTN_WEST"` - `X` (Xbox), `Y` (Nintendo), `Square` (PlayStation)
* `"JOY_BTN_NORTH"` - `Y` (Xbox), `X` (Nintendo), `Triangle` (PlayStation)
* `"JOY_BTN_BACK"` - The `Back` button, aka `-` (Nintendo) or `Select`/`Share` (PlayStation)
* `"JOY_BTN_LSTICK"` - Pressing the Left Stick down
* `"JOY_BTN_RSTICK"` - Pressing the Right Stick down
* `"JOY_BTN_LSHOULDER"` - Left Shoulder Button
* `"JOY_BTN_RSHOULDER"` - Right Shoulder button
* `"JOY_DPAD_UP"` - DPad Up
* `"JOY_DPAD_DOWN"` - DPad Down
* `"JOY_DPAD_LEFT"` - DPad Left
* `"JOY_DPAD_RIGHT"` - DPad Right
* `"JOY_BTN_MISC1"` - misc. additional button, like Xbox Series X share button, PS5 microphone button, Nintendo Switch Pro capture button, Amazon Luna microphone button
* `"JOY_BTN_RPADDLE1"` - Upper or primary paddle, under your right hand (e.g. Xbox Elite paddle P1)
* `"JOY_BTN_LPADDLE1"` - Upper or primary paddle, under your left hand (e.g. Xbox Elite paddle P3)
* `"JOY_BTN_RPADDLE2"` - Lower or secondary paddle, under your right hand (e.g. Xbox Elite paddle P2)
* `"JOY_BTN_LPADDLE2"` - Lower or secondary paddle, under your left hand (e.g. Xbox Elite paddle P4)
* `"JOY_STICK1_UP"` - Moving Left Stick up
* `"JOY_STICK1_DOWN"` - Moving Left Stick down
* `"JOY_STICK1_LEFT"` - Moving Left Stick to the left
* `"JOY_STICK1_RIGHT"` - Moving Left Stick to the right
* `"JOY_STICK2_UP"` - Moving Right Stick up
* `"JOY_STICK2_DOWN"` - Moving Right Stick down
* `"JOY_STICK2_LEFT"` - Moving Right Stick to the left
* `"JOY_STICK2_RIGHT"` - Moving Right Stick to the right
* `"JOY_TRIGGER1"` - Pressing the Left Trigger
* `"JOY_TRIGGER2"` - Pressing the Right Trigger

</details>

## Screenshots

| CVar | Default | |
| --- | --- | --- |
| `r_screenshotFormat` | `0` | `0`: TGA, `1`: BMP, `2`: PNG, `3`: JPG |
| `r_screenshotJpgQuality` | `75` | `1` to `100`. Lower values make smaller files that look worse |
| `r_screenshotPngCompression` | `3` | `0` to `9`. Higher values make smaller files but take noticeably longer |

## Other CVars

### Saving

- `com_disableAutoSaves`: `1` turns off the automatic save at the start of a map. Restarting a map then doesn't try to
  load one either. The default is `0`.
- `com_numQuicksaves`: how many quicksaves to keep before the oldest is overwritten. The default is `4`.

### Mouse and keyboard

- `m_invertLook`: `0` doesn't invert the mouse (default), `1` inverts up and down, `2` left and right, `3` both.
- `in_alwaysRun` and `in_toggleRun`: always run, or switch running on and off with one press of the run button. In
  single player they only work with `in_allowAlwaysRunInSP 1`. All three are `0` by default.
- `in_nograb`: `1` leaves the mouse free while playing, which helps when debugging. The default is `0`.
- `in_grabKeyboard`: `1` keeps shortcuts of the system, like Alt-Tab or the Windows key, from interrupting the game
  while it has the mouse. The default is `0`.
- `in_namePressed`: `1` prints the name of every key and button you press, for writing bindings by hand. The default is
  `0`.
- `in_kbd`: keyboard layout, used to find the console key. The default `auto` detects it.
- `in_tty`: tab completion and history for commands typed in the terminal on Linux and macOS. The default is `1`. It can
  only be set when starting the engine.

### Game

- `g_hitEffect`: `0` turns off the double vision and the tilting of the view when the player takes damage. The default is
  `1`.

### Window and rendering

- `r_fullscreenDesktop`: what `r_fullscreen 1` does. `0` is exclusive fullscreen, which may change the resolution of the
  screen (default). `1` keeps the resolution and works more like a window without borders.
- `com_engineHz`: how many frames per second the engine draws and the game calculates, `30` to `250`. The default `0`
  uses the rate of the display, but at least 60. The game plays the same at any rate. If the computer is too slow for
  it, it draws fewer frames and the game keeps its speed. Network games always run at 60. The settings menu has this as
  "Frames per Second".
- `r_windowResizable`: `1` allows resizing the window (default).
- `r_useSoftParticles`: `1` softens the edges where particles touch walls and other solid things (default). It can cost
  performance.
- `r_enableDepthCapture`: `1` copies the depth buffer to a texture that materials can use as `_currentDepth`. `0`
  doesn't, `-1` does it if soft particles are on (default).
- `r_graphicsValidation`: `1` checks how the engine uses Vulkan and prints mistakes. That needs the
  Vulkan SDK, and a `vid_restart`.
- `r_shadowMapImageSize`: largest width and height of a shadow map in pixels (default: 1024). Larger ones give sharper
  shadows.
- `r_shadowMapAtlasSize`: width and height of the image that all shadow maps share (default: 4096). If they don't fit,
  they get smaller, starting with those of the lights that are farthest away. 4096 needs 64 MB of video memory, 8192
  needs 256 MB.
- `r_shadowCache`: `1` keeps the shadow maps of lights and models that don't move (default), so they aren't drawn again
  for each picture. `0` turns that off, for example to compare.
- `r_shadowCacheSize`: width and height of the image with the shadow maps that are kept (default: 4096). It needs video
  memory in addition to `r_shadowMapAtlasSize`, just as much for the same size. A larger one gives sharper shadows in
  places with many lights.
- `r_antiAliasing`: `1` makes edges smooth with SMAA (default), `0` turns it off
- `r_bloom`: `1` lets bright places glow, as much as the level's [environment](./docs/Environments.md) says (default).
  `0` turns it off
- `r_exposure`: makes 3D views brighter or darker than the environment says, for testing (default: 0). Each step of 1
  doubles the light, and -1 halves it. The HUD and menus stay the same
- `r_toneMapping`: replaces the environment's `toneMapping`, for testing. `-1` uses the environment's (default), `0` is
  `none`, `1` is `neutral` and `2` is `filmic`
- `r_lightScale`: makes all [lights](./docs/Lights.md) this many times as bright (default: 1).
- `r_useProbes`: `1` (default) uses the [probes](./docs/Materials.md#ambient-light-and-reflections) of a level for ambient
  light and reflections. `0` turns both off.
- `r_autoReloadShaders`: `1` (default) loads a [shader](./docs/Materials.md#changes-while-the-game-runs) again when its
  file changes. `0` turns that off.
- `r_shadowMapBlur`: how soft the edges of shadows are, in pixels of the shadow map (default: 2.5).
- `r_shadowMapSamples`: how often a shadow map is read for each pixel (default: 16). Fewer are faster, `1` gives hard
  edges.
- `r_shadowMapSplits`: number of shadow maps for lights with parallel rays, like a sun, from 1 to 5 (default: 4). Each
  one covers a larger distance than the one before.

### Textures

- `image_usePrecompressedTextures`: whether to use `.dds` files.
    - `0`: no, always load the `.tga` files.
    - `1`: yes, in any format (default).
    - `2`: only those in the BC7 (BPTC) format, which looks better than the older S3TC (DXT) formats.
- `image_useCompression`: whether the graphics driver compresses `.tga` textures when they're loaded.
    - `0`: no. This looks best but uses the most video memory.
    - `1`: to S3TC (default).
    - `2`: to BC7, if the graphics card supports it. This looks better than S3TC but can take longer to load.

### Sound

- `s_alReverbGain`: strength of reverb effects, from `0.0` to `1.0`. The default is `0.5`.
- `s_alHRTF`: [HRTF](https://en.wikipedia.org/wiki/Head-related_transfer_function), which improves surround sound on
  headphones. `0`: off, `1`: on, `-1`: OpenAL decides (default). OpenAL can mistake speakers for headphones. The *Audio
  Options* tab of the settings menu shows whether HRTF is on.
- `s_alOutputLimiter`: OpenAL's limiter, which lowers the volume when many loud sounds play at once. `0`: off, `1`: on,
  `-1`: OpenAL decides (default).
- `s_scaleDownAndClamp`: `1` lowers the volume of all sounds to prevent clipping (default).

### Development

- `fs_gameDllPath`: folder to look in first for the game library that comes with the engine. It has no effect on projects
  that have their own library. It can only be set when starting the engine.
- `jobs_numThreads`: number of threads that spread jobs over the CPU cores. The default `-1` leaves one core
  free and uses at most 8 threads. `0` runs everything on the main thread, which can help to find bugs. The console
  command `testJobs` checks that the threads work correctly and shows how much faster they are.
- `imgui_scale`: size of the settings menu and the debug overlay, for example `1.5`. The default `-1` picks a size that fits the screen.
