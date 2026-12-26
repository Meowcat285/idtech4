#  !!! ATTENTION: DO NOT PLAY DOOM3 ONLINE !!!

It turned out that the **multiplayer** code in Doom3 and all sourceports (incl. dhewm3) is **fundamentally insecure**.

As in: remote code execution seems feasible, malicious servers you connect to or clients
connecting to your server may infect your system.

**Do not play** vanilla Doom3 or dhewm3 or any other Doom3 source port **on public servers**.

**Do not host public servers** either, at least not without *sandboxing them thoroughly*.

*Singleplayer* is fine (as long as you're not using non-trustworthy mods),
multiplayer in LAN (or VPN) with only trusted participants should also be fine.

I'm not sure about *Doom3 BFG*, its netcode is quite different and I had no time to check.

Also no idea about *Quake 4 or other idtech4 games*, hard to tell with them being closed source,
*you should probably assume that they're not safe either*.

For dhewm3 I will try to fix those issues in the next update, if that's even possible, but for now it's not safe.

As far as I know the the vulnerabilities are currently not publicly known or actively exploited.
I wouldn't bet on that though...

# ABOUT

A general-purpose game engine based on id Tech 4. It started as a copy of
[dhewm3](https://dhewm3.org), a source port of _Doom 3_, but it isn't made to run _Doom 3_
and doesn't need any of its data.

Games are **projects**: a folder with a project file and the content of the game. The engine
comes with a framework that projects build on, with entities, physics, animation, AI
navigation, triggers, movers, a player and saving. What makes up a particular game, like its
items and rules, belongs to the project and is written in scripts.

- [docs/Projects.md](./docs/Projects.md) describes projects and how to make one
- [docs/GUIs.md](./docs/GUIs.md) describes the GUI system
- [samples/relay](./samples/relay) is a small sample project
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


# GENERAL NOTES

## Configuration

See [Configuration.md](./Configuration.md) for dhewm3-specific configuration, especially for 
using gamepads or the **new settings menu**.

## Compiling

`build.py` builds and runs everything with one command. It needs Python 3.8 or newer and no Python packages.

| macOS and Linux | Windows | |
| --- | --- | --- |
| `./build.py` | `build` | build the engine |
| `./build.py run samples/relay` | `build run samples/relay` | build it, then run a project |
| `./build.py launcher` | `build launcher` | build and run the [project launcher](neo/tools/launcher/README.md) |
| `./build.py viewport` | `build viewport` | build and run the [Qt viewport](neo/tools/viewport/README.md) |

If something is missing, like CMake or a compiler, it shows the command that installs it and asks before
running it. The first build takes a few minutes longer, because it also builds SDL3 and OpenAL Soft.

More options:

- `--debug` builds without optimizations and with assertions
- `--dedicated` also builds the dedicated server
- `--tools` also builds the old editors (Windows only, needs MFC, which is an optional part of Visual Studio)
- `--arch x86` builds for 32 bit Windows
- `-D OPTION=VALUE` sets an option of CMake, for example `-D HARDLINK_GAME=ON`
- arguments after `--` go to the engine: `./build.py run samples/relay -- +set r_fullscreen 0`
- `./build.py clean` deletes the build
- `./build.py --help` lists everything

The programs end up in `build/release/` or `build/debug/`. You can also start them from there, for example with
`build/release/dhewm3 +set fs_project samples/relay`. On macOS the program is
`dhewm3.app/Contents/MacOS/dhewm3`, and `fs_project` needs a full path.

### What it needs

- Windows: Visual Studio 2022 or newer with "Desktop development with C++", or its Build Tools
- macOS: Apple's command line tools (`xcode-select --install`), and [Homebrew](https://brew.sh) for CMake, Ninja and Qt
- Linux: `build.py` knows the packages for Debian, Ubuntu, Fedora and Arch. It has only been tested on Ubuntu

The oldest version of macOS that the engine runs on is 13.

### Using CMake or an IDE

`build.py` only calls [CMake](https://cmake.org/), so you can also use it directly. It has a preset for each kind of build:

```
cd neo
cmake --preset release
cmake --build --preset release
```

Visual Studio, CLion and VS Code can open the `neo` folder and use the same presets. On Windows, use a
"Developer Command Prompt for VS" for the commands above. `cmake -LH ../build/release` lists the options.

CMake finds or builds the libraries by itself, see `neo/sys/cmake/Dependencies.cmake`:

- SDL3 and OpenAL Soft are built from source on Windows and macOS, and become part of the program. On Linux the
  installed ones are used, if there are any. `SYSTEM_LIBS` changes that.
- libcurl comes with macOS, is built from source on Windows and is optional on Linux. It's only needed to download
  files from servers.
- libbacktrace is optional. With it, the engine prints more useful backtraces if it crashes on Linux or macOS.

## dhewm3

Please don't send code from this repository to dhewm3. Parts of it were developed with the help of
AI, and dhewm3 only accepts human-written code.

## Back End Rendering of Stencil Shadows

The Doom 3 GPL source code release **did** not include functionality enabling rendering
of stencil shadows via the "depth fail" method, a functionality commonly known as
"Carmack's Reverse".  
It has been restored in dhewm3 1.5.1 after Creative Labs' [patent](https://patents.google.com/patent/US6384822B1/en)
finally expired.

Note that this did not change the visual appearance of the game, and didn't seem to
make a noticeable performance difference (on halfway-recent hardware) either.


# LICENSE

See COPYING.txt for the GNU GENERAL PUBLIC LICENSE

ADDITIONAL TERMS:  The Doom 3 GPL Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU GPL which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

EXCLUDED CODE:  The code described below and contained in the Doom 3 GPL Source Code release is not part of the Program covered by the GPL and is expressly excluded from its terms.  You are solely responsible for obtaining from the copyright holder a license for such code and complying with the applicable license terms.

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

## PropTree

neo/tools/common/PropTree/*

Copyright (C) 1998-2001 Scott Ramsay

sramsay@gonavi.com

http://www.gonavi.com

This material is provided "as is", with absolutely no warranty expressed
or implied. Any use is at your own risk.

Permission to use or copy this software for any purpose is hereby granted
without fee, provided the above notices are retained on all copies.
Permission to modify the code and to distribute modified code is granted,
provided the above notices are retained, and a notice that the code was
modified is included with the above copyright notice.

If you use this code, drop me an email.  I'd like to know if you find the code
useful.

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
