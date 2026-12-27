# Renderer test

A prototype for the new renderer. It draws two viewports in one Qt window through
[NVRHI](https://github.com/NVIDIA-RTX/NVRHI), the graphics library that RBDOOM-3-BFG's renderer uses. NVRHI
runs on Vulkan and on DirectX 12. The shaders are written in [Slang](https://shader-slang.org/), and the
program compiles them while it runs.

It doesn't use any engine code. It will be deleted once the engine's own renderer works this way.

## Running it

    ./build.py rendertest

On Windows it's `build rendertest`. The computer needs:

- Windows: a graphics driver with DirectX 12 or Vulkan 1.3. The program starts with DirectX 12, and `build rendertest -- --api vulkan` uses Vulkan.
- macOS: macOS 26 and Apple silicon. If [LunarG's Vulkan SDK](https://vulkan.lunarg.com/sdk/home) 1.4.363 or newer is installed, `build.py` uses its KosmicKrisp driver. Otherwise it offers to install Homebrew's `mesa` and `vulkan-loader`.
- Linux: a graphics driver with Vulkan 1.3.

"Measure and copy report" takes about 20 seconds and puts the results in the clipboard. On Windows it measures
DirectX 12 and Vulkan, one after the other.

Drag in a viewport to orbit and scroll to zoom. The top view can be undocked.

You can change `shaders/project/stripes.slang` while the program runs. The ring in the middle uses it, and the
sliders for its material come from the fields in that file. If the file has a mistake, the program shows the
compiler's message and keeps the last version that worked.

## What it draws

The scene has what RBDOOM-3-BFG's renderer needs from a graphics driver: up to 24,000 draw calls that each
write their own constants, skinning in the vertex shader, shadow maps, compressed textures, a floating point
render target, and compute shaders that measure the brightness for tone mapping. The report also lists
the driver features and texture formats that RBDOOM-3-BFG uses and the driver doesn't have.

`--selftest <directory>` tests all of this, saves pictures and quits. `--validation` checks every graphics call.

The report measures the cubes in several ways: with a draw call and constants for each, with a draw call each but
the same constants, without setting the state again either, like the engine does it, and with one instanced draw call.
"Like the engine" is the one to compare graphics systems with: the constants of all objects are in one buffer, and the
state changes for every third draw call. The report also shows where the time of a frame goes. Drivers without timers still get a GPU time from "one frame at a time", where it's the time for waiting.

KosmicKrisp got much faster in 2026. The driver of Vulkan SDK 1.4.341 (February) creates a Metal heap and a buffer
for every draw call whose constants change, and only does so in `vkQueueSubmit`. Since May it takes that memory from a
pool. `build.py` doesn't use SDKs from before 1.4.363, or a Mesa from before 26.2.

Frames per second on an M5 Pro, without waiting for the display:

| Draw calls | SDK 1.4.341 | Mesa 26.3.3 |
| --- | --- | --- |
| 3,092 | 33 | 204 |
| 12,092 | 9 | 171 |
| 24,668 | 4 | 85 |
| 24,668 with the same constants | not measured | 154 |
| the same cubes instanced (98) | not measured | 210 |

So the remaining cost of a draw call is mostly on the CPU, and most of that comes from giving each one its own constants.

On Windows with a Radeon RX 9070 XT, the CPU needs this long to record a frame, in milliseconds:

| Draw calls | DirectX 12 | Vulkan |
| --- | --- | --- |
| 24,668 | 4.5 | 15.0 |
| 24,668 with the same constants | 2.9 | 3.9 |
| 24,668 with the same state | 1.8 | 1.7 |
| the same cubes instanced (98) | 0.6 | 0.7 |

With new constants, NVRHI only changes one address in DirectX 12, but binds all images and buffers again in Vulkan. The
engine avoids that: the constants of all draw calls are in one buffer, and it only sets the state when it changes.

## When a driver doesn't answer

NVRHI's functions for waiting have no time limit, and its `getTimerQueryTime` loops until the driver has a
result. The KosmicKrisp driver of Vulkan SDK 1.4.341 doesn't have timers yet, and the window froze in that loop. So the prototype uses none of
them. It waits for the GPU for 10 seconds at most, only asks for timings that are ready, and shows an error when
the device is lost. If a call into the driver doesn't return at all, the program prints which one it was and ends
after 15 seconds.

`--simulate` with `no-timings`, `gpu-hang`, `device-lost` or `stuck-call` behaves like such a driver.

## Shader bindings

NVRHI expects textures, samplers, constants and writable buffers at different binding numbers in Vulkan.
Slang can shift the numbers with `-fvk-t-shift` and similar options, and RBDOOM-3-BFG's shaders work that way.
But with those options everything in a `ParameterBlock` gets the same number, or the compiler stops with an
internal error (Slang 2026.23.1).

So the engine's shaders here say their Vulkan binding numbers themselves. A material model's block gets its
numbers from Slang, and the program reads them through reflection.

## What an exported Mac game needs

These files, in the app:

    Contents/Frameworks/libvulkan.1.dylib                        the Vulkan loader
    Contents/Frameworks/libvulkan_kosmickrisp.dylib              the driver
    Contents/Resources/vulkan/icd.d/libkosmickrisp_icd.json      tells the loader where the driver is

The app also has to set `VK_DRIVER_FILES` to that JSON file before it loads Vulkan, so that it doesn't pick up a
driver that happens to be installed. Players don't have to install anything, but they need macOS 26 and Apple silicon.

The driver has to come from LunarG's Vulkan SDK 1.4.363 or newer. It only depends on libraries that are part of macOS. Homebrew's
depends on other Homebrew libraries, so it only works on Macs that have those.

## Credits

`GraphicsDevice_VK.cpp` and `GraphicsDevice_DX12.cpp` in [neo/renderer/NVRHI](../../renderer/NVRHI) are based on the device managers of
[RBDOOM-3-BFG](https://github.com/RobertBeckebans/RBDOOM-3-BFG), which come from NVIDIA's Donut.
