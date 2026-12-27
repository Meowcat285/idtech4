# Editor

The editor is a build of its own: the same engine as in the game, plus Qt and the editor's code. The game never contains
either of them. Code of the engine that only the editor needs goes behind `ID_EDITOR`, but classes have to look the same in
both builds, because they share the game library.

So far it's only the viewport prototype. It shows the engine's rendered view inside a Qt 6 window.
It needs no Doom 3 data and no game library: the scene is made in code and `base/` has a few original materials.

## Build and run

    ./build.py editor

On Windows it's `build editor`. This also offers to install or download Qt if there is none. Set `QT_DIR` to use a Qt
of your own, for example `C:\Qt\6.8.3\msvc2022_64`. `--no-run` only builds it.

The workflow `.github/workflows/editor.yml` uploads a ready-made Windows program and macOS app with every run.

`editor --selftest <directory>` checks rendering, a second view, a Qt control, selecting, resizing, undocking
and hiding, saves pictures of each and returns 0 if everything passed.

The look is in [tools/style](../style/README.md). *View > Style Gallery* shows every control in it.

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
