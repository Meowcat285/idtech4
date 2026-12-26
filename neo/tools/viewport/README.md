# Qt viewport prototype

Shows the engine's rendered view inside a Qt 6 window, to find out how the planned editor should do it.
It needs no Doom 3 data and no game library: the scene is made in code and `base/` has a few original materials.

It isn't the editor. Once the editor has its own viewport, this folder can go.

## Build and run

You need CMake, Qt 6, SDL2 or SDL3, and OpenAL Soft. Run the commands from the repository's folder.
If you already have it, get this branch first: `git fetch origin && git switch claude/project-thread-5lk939`

macOS:

    brew install cmake ninja qtbase sdl3 openal-soft
    cmake -G Ninja -S neo -B build-viewport -DQT_VIEWPORT=ON -DCORE=OFF -DBASE=OFF -DD3XP=OFF \
        -DSDL2=OFF -DSDL3=ON -DCMAKE_PREFIX_PATH="$(brew --prefix qtbase);$(brew --prefix sdl3)" \
        -DOPENAL_LIBRARY="$(brew --prefix openal-soft)/lib/libopenal.dylib" \
        -DOPENAL_INCLUDE_DIR="$(brew --prefix openal-soft)/include"
    cmake --build build-viewport
    build-viewport/qtviewport.app/Contents/MacOS/qtviewport

Linux: install `qt6-base-dev libsdl2-dev libopenal-dev`, then use the same commands without the options after `-DD3XP=OFF`.
The program is `build-viewport/qtviewport`.

Windows: the workflow `.github/workflows/qtviewport.yml` has the commands. It also uploads a ready-made
Windows program and macOS app with every run.

`qtviewport --selftest <directory>` checks rendering, a second view, a Qt control, selecting, resizing, undocking
and hiding, saves pictures of each and returns 0 if everything passed.

## How it works

| File | Purpose |
|---|---|
| `main.cpp` | The Qt side: windows, input, the OpenGL context, the self test |
| `ViewportEngine.h` | The boundary. Neither side sees the other's headers |
| `ViewportEngine.cpp` | The engine side: starts the engine systems that rendering needs, makes the scene |
| `glimp_host.cpp` | Replaces `sys/glimp.cpp`, so that the renderer uses the host's window and context |

- Qt owns one OpenGL context, which every viewport shares. The engine's textures and buffers don't depend on any window.
- Each viewport is a native child window (`QWindow` with `QWidget::createWindowContainer`), so the renderer draws to
  `GL_BACK` as usual. `QOpenGLWidget` would redirect it to a framebuffer object, which the renderer's
  `glDrawBuffer( GL_BACK )` and `glReadBuffer( GL_BACK )` calls don't support, and it loses its context when a dock
  is moved to another window.
- The context has to be OpenGL 2.1 without a core profile, because the renderer uses fixed functions and ARB programs.
- SDL is only used for threads and timers. Its video part is never started.
- `idCommon::Init()` can't be used, because it also loads the game library, starts a session and opens a window.
  `InitSystems()` repeats the parts that rendering needs.

## Results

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

## Advice for the editor

- Keep this design: Qt owns the windows and one shared context, viewports are native child windows, and the renderer
  only sees the host interface.
- Give the engine a startup path without a session, a game library or a window, instead of the copy in `InitSystems()`.
- Draw viewport overlays with the renderer, not with Qt widgets.
- OpenGL is fast enough to start with on macOS. Apple has deprecated it, so plan to replace the renderer's OpenGL code later.
  A Metal or Vulkan renderer can draw to the same kind of child window.
