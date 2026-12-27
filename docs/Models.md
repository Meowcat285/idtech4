# Models

Models, their skeletons and their animations are [glTF 2.0](https://www.khronos.org/gltf/) files, either `.glb` or
`.gltf`. LWO and MD5 models are no longer supported.

Skinned files become animated models, all others become static models. A static model combines everything in the
file's default scene.

## Units and axes

| glTF | Engine |
|---|---|
| 1 meter | 39.37 units (1 unit is 1 inch) |
| Up is +Y | Up is +Z |
| Forward is +Z | Forward is +X |

Blender's glTF exporter does its own part of this. Model in meters with the character facing -Y (the front view), and it
faces forward in the engine.

## Materials

The name of the glTF material is the name of the material declaration, for example `textures/base/crate`. The textures
and colors in the glTF file aren't used. The engine ignores anything after a dot, so Blender's `crate.001` is `crate`.

Static models can also be used for collision, with the same surface flags as any other material. For objects that physics
moves, the parts of the model have to be convex, see [Physics.md](./Physics.md#moveable-entities).

## Skeletons

The first joint carries the movement of the whole model. If the topmost bone is called `root` or `origin` it is used
for that. Otherwise the engine adds a joint called `origin` that never moves, and animations play in place.

Meshes that are parented to a bone without being skinned follow that bone.

## Animations

Model declarations name the file and the animation in it, separated by a colon. Use quotes if there is a space:

    model player {
        mesh    models/player/player.glb

        anim idle {
            file    models/player/player.glb:idle
        }
        anim walk {
            file    models/player/player.glb:walk
            frame   5 footstep
        }
        anim wave {
            file    "models/player/gestures.glb:wave hello"
        }
    }

Without a colon, the first animation in the file is used.

`frame` does something when the animation gets to that frame, such as playing a sound or starting an attack. The console
command `listFrameCommands` lists what is possible, and [scripts can add their own](./Scripting.md#frame-commands).

Animations can be in other files than the mesh, as long as these have the same skeleton with a skin. Blender also
writes the skin if only the armature is exported.

The first key is frame 1. The frame rate is the lowest of 24, 25, 30, 48, 50, 60 and 120 at which all keys are on a
frame, or 60 if there is none.

## Cameras

Camera animations are glTF files too, and `md5camera` files are no longer supported. Entities with the
spawnclass `idCameraAnim` name the file and the animation the same way as models do:

    "anim"          "intro"
    "anim intro"    "cameras/intro.glb:flyby"

The engine uses the camera that is moved by the animation, or the first camera of the file if there is none. A file
without animations is a camera that stands still. Only perspective cameras work.

The vertical field of view is the one of the glTF camera. The width depends on the shape of the player's screen. An
animated field of view needs the glTF extension `KHR_animation_pointer`.

Between frames the camera moves smoothly. To cut to another shot instead, do one of these:

- Use keys with `STEP` interpolation.
- Give the camera a custom property called `cuts`, a list of integers with the first frame of every new shot. The first
  key of the animation is frame 1.

Blender's glTF exporter needs these settings:

| For | Setting |
|---|---|
| Cameras at all | Include > Cameras |
| The `cuts` property | Include > Custom Properties, and add the property to the camera object, not to its data |
| An animated focal length | Animation mode "Scene", without splitting by object, and animation pointers turned on |

## Limits

- Joints can't be scaled by animations.
- Morph targets are ignored.
- Draco and meshopt compression aren't supported. Turn compression off when exporting.
- Skinned models always get smooth normals, even if the file has hard edges. Static models use the normals of the file.
