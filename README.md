# idTech4

idTech4 is a general-purpose engine for making standalone games on Windows, Linux and macOS. It's built from id
Software's id Tech 4, the engine of _Doom 3_, and aims to make that engine as convenient to work with as a modern one.

The code started as a copy of [dhewm3](https://dhewm3.org), a source port of _Doom 3_. This engine isn't meant for
playing or modding _Doom 3_: it needs none of its data, and old maps, mods and scripts aren't expected to work.

**The engine is in early development and isn't ready for making a game.** The editor can only show assets so far, and changes to file
formats and scripts can break existing projects.

## Goals

- Every game is a project in its own folder, separate from the engine. A launcher creates and opens projects.
- All editing happens in one program, which starts with an asset browser. Opening an asset there brings up the right
  tool for it, such as the map editor or an editor for GUIs or materials. Types without their own editor get a form
  made from their fields.
- Games are written in [AngelScript](https://www.angelcode.com/angelscript/). Scripts can do everything that C++ game
  code can, including adding new types of entities and decls (the text files that define things like materials and
  sounds).
- A project can add C++ code of its own. Projects without any don't need a compiler.
- The editor is a separate build made with Qt, so finished games don't include it.

The editor is partly inspired by id Software's [idStudio](https://idstudio.idsoftware.com/), which comes with the mod
tools for _Doom Eternal_.

## Status

| | |
| --- | --- |
| Projects without _Doom 3_ data | works, see [docs/Projects.md](./docs/Projects.md) |
| Models, animations and cameras from glTF files | works, see [docs/Models.md](./docs/Models.md) |
| Collisions and moving objects with [Jolt Physics](https://github.com/jrouwe/JoltPhysics) | works, see [docs/Physics.md](./docs/Physics.md) |
| AI navigation with [Recast](https://github.com/recastnavigation/recastnavigation) | works, see [docs/Navigation.md](./docs/Navigation.md) |
| Building with one command | works, see [Compiling](#compiling) |
| Project launcher | works: creates projects, opens them in the editor, plays and exports them, see [its README](./neo/tools/launcher/README.md) |
| AngelScript for entities, players, AI, map rules, cvars and console commands, with hot reload | works, see [docs/Scripting.md](./docs/Scripting.md) |
| AngelScript for new types of decls | works, see [docs/Decls.md](./docs/Decls.md) |
| Editor | opens a project, shows its assets, edits its decls and moves things in its levels, see [its README](./neo/tools/editor/README.md). Other assets still open in another program |
| Physically based materials, and a project's own shaders | works, see [docs/Materials.md](./docs/Materials.md) |
| Point, spot, directional and volume lights with real units | works, see [docs/Lights.md](./docs/Lights.md) |
| C++ code in projects | works, see [docs/Cpp.md](./docs/Cpp.md) |
| Asset browser | works: folders, search, types, pictures, a preview, renaming, deleting, and finding what uses an asset |
| General decl editor | works: a form made from the keys of each type, also those of a game, with inherited values, undo and a text view. Materials only have the text |
| The rest of the map editor, then editors for GUIs, materials, particles and articulated figures | planned |

## How it's organized

A project is a folder with a project file and the content of the game. The engine comes with a framework that projects
build on, with entities, physics, animation, AI navigation, triggers, movers, a player and saving. Whatever makes up a
particular game, like its items and rules, is written in the project's scripts.

- [docs/Projects.md](./docs/Projects.md) describes projects and how to make one
- [docs/Levels.md](./docs/Levels.md) describes the files of a level
- [docs/Scripting.md](./docs/Scripting.md) describes how to write a game in scripts
- [docs/Decls.md](./docs/Decls.md) describes the format of definitions like sounds, particles and entities
- [docs/Materials.md](./docs/Materials.md) describes materials, and how to write shaders for them
- [docs/Lights.md](./docs/Lights.md) describes the kinds of lights and their brightness
- [docs/Environments.md](./docs/Environments.md) describes the brightness, bloom and colors of a level
- [docs/Cpp.md](./docs/Cpp.md) describes how to add C++ code to a project
- [docs/Models.md](./docs/Models.md) describes models, animations and how to export them from Blender
- [docs/Physics.md](./docs/Physics.md) describes physics and objects that can be moved
- [docs/Navigation.md](./docs/Navigation.md) describes how AI finds its way
- [docs/GUIs.md](./docs/GUIs.md) describes the GUI system
- [samples/relay](./samples/relay) is a small sample project, [samples/physics](./samples/physics) shows and tests physics,
  and [samples/arena](./samples/arena) is a small multiplayer game
- `./build.py launcher` starts the [project launcher](./neo/tools/launcher/README.md), which creates and opens projects

| Folder | |
| --- | --- |
| `neo/` | source code of the engine, `neo/game/` is the framework |
| `base/` | content that every project can use: default materials, shaders, fonts, menus, entity definitions |
| `samples/` | sample projects |
| `templates/` | what new projects are made from |
| `utils/` | tools to make the files in `base/` |

To [compile](#compiling) the engine and run the sample: `./build.py run samples/relay`, or
`build run samples/relay` on Windows.

## Configuration

See [Configuration.md](./Configuration.md) for the settings menu, the console, gamepads and the most useful settings.

## Compiling

`build.py` builds and runs everything with one command. It needs Python 3.8 or newer and no Python packages.

| macOS and Linux | Windows | |
| --- | --- | --- |
| `./build.py` | `build` | build the engine |
| `./build.py run samples/relay` | `build run samples/relay` | build it, then run a project |
| `./build.py editor samples/relay` | `build editor samples\relay` | build the [editor](neo/tools/editor/README.md) and open a project in it |
| `./build.py mapcompiler` | `build mapcompiler` | build the [map compiler](docs/Projects.md#levels) |
| `./build.py launcher` | `build launcher` | build and run the [project launcher](neo/tools/launcher/README.md) |
| `./build.py rendertest` | `build rendertest` | build and run the [prototype of the new renderer](neo/tools/rendertest/README.md) |

If something is missing, like CMake or a compiler, it shows the command that installs it and asks before
running it. The game and the editor are separate builds, in `build/release/` and `build/editor-release/`. Only the
editor contains Qt and editor code. The first build takes a few minutes longer, because it also builds libraries such as
SDL3 and OpenAL Soft.

More options:

- `--debug` builds without optimizations and with assertions
- `--dedicated` also builds the dedicated server
- `-D OPTION=VALUE` sets an option of CMake, for example `-D HARDLINK_GAME=ON`
- `-D WARNINGS_AS_ERRORS=ON` stops the build at compiler warnings, like the checks on GitHub do
- arguments after `--` go to the engine: `./build.py run samples/relay -- +set r_fullscreen 0`
- `./build.py clean` deletes the builds of the game, the editor and the renderer test, with `--debug` the ones for debugging
- `./build.py --help` lists everything

The programs end up in `build/release/` or `build/debug/`. You can also start them from there, for example with
`build/release/dhewm3 +set fs_project samples/relay`. On macOS the program is
`dhewm3.app/Contents/MacOS/dhewm3`, and `fs_project` needs a full path.

### What it needs

- Windows: Visual Studio 2022 or newer with "Desktop development with C++", or its Build Tools
- macOS: Apple's command line tools (`xcode-select --install`), and [Homebrew](https://brew.sh) for CMake, Ninja and Qt
- Linux: `build.py` knows the packages for Debian, Ubuntu, Fedora and Arch. It has only been tested on Ubuntu

The engine runs on macOS 26 or newer with Apple silicon, because its Vulkan driver needs that. `build.py` installs the
driver from Homebrew if you don't have LunarG's Vulkan SDK. The map compiler also runs on macOS 13 and newer.

### Using CMake or an IDE

`build.py` only calls [CMake](https://cmake.org/), so you can also use it directly. It has a preset for each kind of build:

```
cd neo
cmake --preset release
cmake --build --preset release
```

Visual Studio, CLion and VS Code can open the `neo` folder and use the same presets. On Windows, use a
"Developer Command Prompt for VS" for the commands above. `cmake -LH ../build/release` lists the options.

The build needs Python 3.8 or newer for `neo/sys/cmake/reflect.py`, also without `build.py`.

CMake finds or builds the libraries by itself, see `neo/sys/cmake/Dependencies.cmake`. It keeps the downloaded files in
`build/downloads/`, so that every kind of build can use them. `DOWNLOADS_DIR` changes that:

- SDL3 and OpenAL Soft are built from source on Windows and macOS, and become part of the program. On Linux the
  installed ones are used, if there are any. `SYSTEM_LIBS` changes that. All kinds of build
  share the finished libraries, which are kept in `build/libraries/`. `LIBRARIES_DIR` changes that.
- GameNetworkingSockets and Protocol Buffers, which it needs, are always built from source and become part of the program.
  For encryption they use the installed OpenSSL on Linux, and libsodium, which is also built from source, on Windows and macOS.
- Jolt Physics and Recast are always built from source and become part of the program.
- NVRHI and Slang are for the renderer, which uses Vulkan.
  They are always downloaded.
- libbacktrace is optional. With it, the engine prints more useful backtraces if it crashes on Linux or macOS.

## Network play

**Don't run public servers or join servers you don't trust yet.** Connections use Valve's
[GameNetworkingSockets](https://github.com/ValveSoftware/GameNetworkingSockets), but the code that reads the messages of
the game still comes from _Doom 3_. The developer of dhewm3 [warns](https://github.com/dhewm/dhewm3#readme) that a malicious
server or player may be able to run code on your computer. This engine checks more of the data that it receives, but nobody
has tried to attack it yet. Connections are encrypted, but nothing proves who the server is. Someone who controls the
network between the two computers could still pretend to be the server.

`spawnServer` in the console starts a server, `LANScan` and `listServers` find the ones in the local network, and
`connect` takes an address or a number from that list. A game can make its own
[server browser](./docs/Scripting.md#finding-and-joining-servers) with scripts. Everyone needs the same version of the game: the server refuses
players whose scripts, decls (such as entity definitions and materials) or maps are different. To find out which file it
is, set `net_verbose 1` on both sides and compare the `content:` lines in the console.

Players connect to UDP port 27666, or the one in `net_port`. The search for servers uses the port 10 above it, 27676. Both
have to be open in the server's firewall. `net_forceDrop 10` loses 10% of the packets and `net_forceLatency 50` delays them by
50 milliseconds, to test how a game plays on a bad connection.

The rules of a multiplayer game are scripts. The engine comes with [default ones](./docs/Scripting.md#default-rules) for
scores, teams, chat and votes, and [samples/arena](./samples/arena) shows them.

## Credits

[id Software](https://www.idsoftware.com) made id Tech 4 and released the source code of _Doom 3_ under the GPL.
[dhewm3](https://dhewm3.org) and its contributors got that code working on current systems and added many features,
which are listed in [Changelog.md](./Changelog.md).

The job system comes from [_Doom 3 BFG Edition_](https://github.com/id-Software/DOOM-3-BFG), also by id Software, and from
[RBDOOM-3-BFG](https://github.com/RobertBeckebans/RBDOOM-3-BFG), which Robert Beckebans and its contributors developed
from it. So do parts of the renderer. The map compiler, `mapcompiler`, is modeled on the one in RBDOOM-3-BFG.

The variable frame rate is modeled on the one in _Doom 3 BFG Edition_. Many of the places in the game code that needed
changes for it were found by the work on high frame rates in dhewm3 and [The Dark Mod](https://www.thedarkmod.com).

The way shadow maps are kept for what doesn't move is based on the shadow cache of
[s&box](https://github.com/Facepunch/sbox-public) by Facepunch Studios, which is under the MIT license. So is the way lightmaps
are laid out and calculated without ray tracing hardware.

[xatlas](https://github.com/jpcy/xatlas) by Jonathan Young lays out models for lightmaps.

The light of rects and capsules is calculated as in
[Real-Time Polygonal-Light Shading with Linearly Transformed Cosines](https://eheitzresearch.wordpress.com/415-2/) by Eric
Heitz, Jonathan Dupuy, Stephen Hill and David Neubelt, with the tables from
[their code](https://github.com/selfshadow/ltc_code).

Smooth edges come from [SMAA](https://github.com/iryoku/smaa) by Jorge Jimenez and others.

Connections between players use [GameNetworkingSockets](https://github.com/ValveSoftware/GameNetworkingSockets) by Valve.

Collisions and moving objects use [Jolt Physics](https://github.com/jrouwe/JoltPhysics) by Jorrit Rouwe.

AI finds its way with [Recast and Detour](https://github.com/recastnavigation/recastnavigation) by Mikko Mononen and its
contributors.

None of them are involved in this project.

Please don't send code from this repository to dhewm3. Parts of it were developed with the help of AI, and dhewm3 only
accepts human-written code.

# License

See COPYING.txt for the GNU GENERAL PUBLIC LICENSE

If you distribute a game made with this engine, you also have to offer the engine's source code under the GPL. Expect the
same for the project's C++ code. Art, sounds and other assets can generally keep their own license.

ADDITIONAL TERMS:  The Doom 3 GPL Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU GPL which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

EXCLUDED CODE:  The code described below and contained in the Doom 3 GPL Source Code release is not part of the Program covered by the GPL and is expressly excluded from its terms.  You are solely responsible for obtaining from the copyright holder a license for such code and complying with the applicable license terms.

## NVRHI device and swap chain

neo/renderer/NVRHI/GraphicsDevice_VK.cpp

The MIT License (MIT)

Copyright (c) 2014-2021, NVIDIA CORPORATION. All rights reserved.
Copyright (C) 2022 Stephen Pridham (id Tech 4x integration)
Copyright (C) 2023 Stephen Saunders (id Tech 4x integration)
Copyright (C) 2023 Robert Beckebans (id Tech 4x integration)

Permission is hereby granted, free of charge, to any person obtaining a
copy of this software and associated documentation files (the "Software"),
to deal in the Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, sublicense,
and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
DEALINGS IN THE SOFTWARE.

## Linearly transformed cosines (light of rects and capsules)

neo/renderer/LTC/LtcTables.h, and parts of base/shaders/light.slang

Copyright (c) 2017, Eric Heitz, Jonathan Dupuy, Stephen Hill and David Neubelt.
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

* If you use (or adapt) the source code in your own work, please include a
  reference to the paper:

  Real-Time Polygonal-Light Shading with Linearly Transformed Cosines.
  Eric Heitz, Jonathan Dupuy, Stephen Hill and David Neubelt.
  ACM Transactions on Graphics (Proceedings of ACM SIGGRAPH 2016) 35(4), 2016.
  Project page: https://eheitzresearch.wordpress.com/415-2/

* Redistributions of source code must retain the above copyright notice, this
  list of conditions and the following disclaimer.

* Redistributions in binary form must reproduce the above copyright notice,
  this list of conditions and the following disclaimer in the documentation
  and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## s&box (shadow cache and lightmaps)

neo/renderer/ShadowCache.*, neo/renderer/Lightmap.*, neo/renderer/NVRHI/Lightmap_NVRHI.cpp and
base/shaders/lightmapbake.slang are based on its design

Copyright (c) 2025 Facepunch Studios Ltd

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## SMAA

base/shaders/SMAA.hlsl, neo/renderer/SMAA/*

Copyright (C) 2013 Jorge Jimenez (jorge@iryoku.com)
Copyright (C) 2013 Jose I. Echevarria (joseignacioechevarria@gmail.com)
Copyright (C) 2013 Belen Masia (bmasia@unizar.es)
Copyright (C) 2013 Fernando Navarro (fernandn@microsoft.com)
Copyright (C) 2013 Diego Gutierrez (diegog@unizar.es)

Permission is hereby granted, free of charge, to any person obtaining a copy
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to
do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software. As clarification, there
is no requirement that the copyright notice and permission be included in
binary distributions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Jolt Physics

Downloaded when building the engine

Copyright 2021 Jorrit Rouwe

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation
files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy,
modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## xatlas

Downloaded when building the engine

Copyright (c) 2018-2020 Jonathan Young

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Recast and Detour

Downloaded when building the engine

Copyright (c) 2009 Mikko Mononen memon@inside.org

This software is provided 'as-is', without any express or implied
warranty.  In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not
claim that you wrote the original software. If you use this software
in a product, an acknowledgment in the product documentation would be
appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be
misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.

## AngelScript

Downloaded when building the engine

Copyright (c) 2003-2026 Andreas Jonsson

This software is provided 'as-is', without any express or implied
warranty. In no event will the authors be held liable for any
damages arising from the use of this software.

Permission is granted to anyone to use this software for any
purpose, including commercial applications, and to alter it and
redistribute it freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you
   must not claim that you wrote the original software. If you use
   this software in a product, an acknowledgment in the product
   documentation would be appreciated but is not required.

2. Altered source versions must be plainly marked as such, and
   must not be misrepresented as being the original software.

3. This notice may not be removed or altered from any source
   distribution.

The original version of this library can be located at:
http://www.angelcode.com/angelscript/

Andreas Jonsson
andreas@angelcode.com

## GameNetworkingSockets

neo/libs/gamenetworkingsockets/*

Copyright (c) 2018, Valve Corporation
All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
this list of conditions and the following disclaimer in the documentation and/or
other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its contributors
may be used to endorse or promote products derived from this software without
specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## Dear ImGui

neo/libs/imgui/*

The MIT License (MIT)

Copyright (c) 2014-2024 Omar Cornut

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Base64 implementation

neo/idlib/Base64.cpp

Copyright (c) 1996 Lars Wirzenius.  All rights reserved.

June 14 2003: TTimo <ttimo@idsoftware.com>

modified + endian bug fixes

http://bugs.debian.org/cgi-bin/bugreport.cgi?bug=197039

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:

1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.

## miniz

src/framework/miniz/*

The MIT License (MIT)

Copyright 2013-2014 RAD Game Tools and Valve Software
Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC

All Rights Reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.

## IO on .zip files using minizip

src/framework/minizip/*

Copyright (C) 1998-2010 Gilles Vollant (minizip) ( http://www.winimage.com/zLibDll/minizip.html )

Modifications of Unzip for Zip64
Copyright (C) 2007-2008 Even Rouault

Modifications for Zip64 support
Copyright (C) 2009-2010 Mathias Svensson ( http://result42.com )

This software is provided 'as-is', without any express or implied
warranty.  In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not
   claim that you wrote the original software. If you use this software
   in a product, an acknowledgment in the product documentation would be
   appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.

## MD4 Message-Digest Algorithm

neo/idlib/hashing/MD4.cpp

Copyright (C) 1991-2, RSA Data Security, Inc. Created 1991. All
rights reserved.

License to copy and use this software is granted provided that it
is identified as the "RSA Data Security, Inc. MD4 Message-Digest
Algorithm" in all material mentioning or referencing this software
or this function.

License is also granted to make and use derivative works provided
that such works are identified as "derived from the RSA Data
Security, Inc. MD4 Message-Digest Algorithm" in all material
mentioning or referencing the derived work.

RSA Data Security, Inc. makes no representations concerning either
the merchantability of this software or the suitability of this
software for any particular purpose. It is provided "as is"
without express or implied warranty of any kind.

These notices must be retained in any copies of any part of this
documentation and/or software.

## MD5 Message-Digest Algorithm

neo/idlib/hashing/MD5.cpp

This code implements the MD5 message-digest algorithm.
The algorithm is due to Ron Rivest.  This code was
written by Colin Plumb in 1993, no copyright is claimed.
This code is in the public domain; do with it what you wish.

## CRC32 Checksum

neo/idlib/hashing/CRC32.cpp

Copyright (C) 1995-1998 Mark Adler

## stb_image and stb_vorbis

neo/renderer/stb_image.h
neo/sound/stb_vorbis.h

Used to decode JPEG and OGG Vorbis files.

from https://github.com/nothings/stb/

Copyright (c) 2017 Sean Barrett

Released under MIT License and Unlicense (Public Domain)

## Brandelf utility

neo/sys/linux/setup/brandelf.c

Copyright (c) 1996 Søren Schmidt
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:
1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer
   in this position and unchanged.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.
3. The name of the author may not be used to endorse or promote products
   derived from this software withough specific prior written permission

THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

`$FreeBSD: src/usr.bin/brandelf/brandelf.c,v 1.16 2000/07/02 03:34:08 imp Exp $`

## makeself - Make self-extractable archives on Unix

neo/sys/linux/setup/makeself/*, neo/sys/linux/setup/makeself/README
Copyright (c) Stéphane Peter
Licensing: GPL v2
