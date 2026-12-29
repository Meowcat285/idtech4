# Lights

A light is an entity. There are six kinds:

| Entity | |
| --- | --- |
| `light_point` | shines in all directions, like a light bulb |
| `light_spot` | shines in a cone, like a flashlight |
| `light_directional` | shines everywhere from the same direction, like the sun |
| `light_rect` | a panel that shines to one side, like a screen, a window or a ceiling lamp |
| `light_capsule` | a tube, like a neon light |
| `light_volume` | a box with fog, or with light that comes from everywhere |

```
entity lamp {
	classname	light_point
	origin	0 0 120
	brightness	1500
	temperature	2700
	radius	300
}
```

## Brightness

`brightness` has a real unit. For most lights it's lumens, which is printed on the package of every light
bulb. For `light_directional` and `light_volume` it's lux, the light that arrives on a surface.

| Light | |
| --- | --- |
| candle | 12 lumens |
| light bulb | 800 to 1500 lumens |
| lamp for an office ceiling | 3000 to 5000 lumens |
| lamp for a high hall | 15000 to 30000 lumens |
| full moon | 0.2 lux |
| overcast day | 1000 to 10000 lux |
| sun | 100000 lux |

With an `exposure` of 0, a white surface is as bright as the screen can be when it gets 100 lux. For a level in daylight,
use smaller numbers for the sun, or lower the `exposure` of its [environment](Environments.md): each step of -1 halves
everything, so real sunlight needs about -10.

Light gets darker with the square of the distance, as in the real world: twice as far away, a surface gets a quarter of it.
One unit is an inch, so a lamp of 1500 lumens gives 30 lux at 79 units (2 meters) and 7 lux at twice that. It never gets
completely dark that way, so `radius` says where the light ends. The light fades out before it gets there. A smaller
`radius` is faster, because fewer things get light, and doesn't change how bright it is close to the lamp.

## Keys

All kinds have these:

| Key | Default | |
| --- | --- | --- |
| `brightness` | 1500 or 100 | in lumens or lux, see above |
| `_color` | `1 1 1` | color of the light |
| `temperature` | 6500 | tints the light like a lamp of this temperature in Kelvin, without making it darker. 2700 is a warm bulb, 4000 an office, 6500 is neutral, and higher ones are blue |
| `texture` | `lights/default` | a material, for lights that flicker. In a `light_spot`, a `light_rect` and a `light_volume`, its image is visible too |
| `noshadows` | 0 | nothing throws a shadow. That's a lot faster |
| `nospecular` | 0 | no highlights |
| `start_off` | 0 | off until something triggers it |
| `mobility` | `movable`, or `static` for rects and capsules | how much of it is baked, see [Baked light](#baked-light) |

Lights shine along the X axis of their `rotation`. A `light_spot` or `light_directional` without a rotation shines to the
east.

`light_point` and `light_spot`:

| Key | Default | |
| --- | --- | --- |
| `radius` | 300 | nothing farther away than this gets light |
| `source_radius` | 2 | size of what glows. A larger one has a larger highlight on smooth surfaces. The shadows stay the same |

`light_spot`:

| Key | Default | |
| --- | --- | --- |
| `inner_angle` | 30 | degrees from the middle to where it gets darker |
| `outer_angle` | 45 | degrees from the middle to where it ends, up to 85 |

The angles don't change how bright the middle is, so you can adjust the cone without having to change `brightness`.

`light_rect`:

| Key | Default | |
| --- | --- | --- |
| `radius` | 300 | nothing farther away from its sides than this gets light |
| `width` | 48 | along the Y axis |
| `height` | 24 | along the Z axis |

`light_capsule`:

| Key | Default | |
| --- | --- | --- |
| `radius` | 300 | nothing farther away from it than this gets light |
| `length` | 48 | along the X axis, without the round ends |
| `source_radius` | 1 | how thick it is, from the middle to its surface |

See [Rects and capsules](#rects-and-capsules) for when to use them.

`light_directional`:

| Key | Default | |
| --- | --- | --- |
| `shadow_distance` | 4096 | how far from the viewer it has shadows. They are sharper with less |

It doesn't matter where the entity is.

`light_volume`:

| Key | Default | |
| --- | --- | --- |
| `size` | `600 600 600` | width of the box in each direction |

It never has shadows or highlights. Fog needs a material with `fogLight` as its `texture`.

[Probes](Materials.md#ambient-light-and-reflections) look better as the ambient light of a level,
because they get it from the surroundings.

## Rects and capsules

These two have a shape. Smooth surfaces show a reflection of the whole lamp, and shadows get softer the farther they are
from what throws them.

```
entity screen {
	classname	light_rect
	origin	0 0 80
	width	64
	height	36
	brightness	3000
	texture	lights/screen
}
```

- They take more work for each pixel than a `light_point` or a `light_spot`, most of all with shadows. Use them where the
  shape is visible, and `noshadows` where nobody would miss the shadows.
- The light is invisible itself, like all others. Put a model or a surface with a glowing material where it is. A model
  around the light has to be behind it or not throw shadows, or the light stays inside.
- A `light_rect` only shines along its X axis. Nothing behind it gets light.
- `brightness` is for the whole lamp, so a larger one with the same `brightness` glows less in each place.
- With a `texture`, surfaces get light in the colors of the closest part of the image, and reflections show the image.
  A dark image makes the light darker.
- The shadows of the first eight in view are calculated for a quarter of the pixels, and the others use the ones next to
  them. `r_halfSizeSoftShadows 0` calculates them for every pixel, to compare. `r_shadowMapSamples` changes how smooth
  the edges are.
- The shadows are an estimate, because shadow maps only see the light from its middle. They are good for lamps that are
  small compared to the room, and can be wrong right next to a large one.

## Scripts

All of them are an `idLight@` in scripts:

```
idLight@ light = cast<idLight>( FindEntity( "lamp" ) );
light.SetBrightness( 3000 );
light.SetTemperature( 4000 );
light.FadeOutLight( 2 );
```

`SetRadius` and `SetConeAngles( inner, outer )` change the other settings.

## Shadows of things that don't move

Lights and models that haven't moved for two seconds keep their shadow maps, so only what moves is drawn again. That
makes these lights a lot cheaper:

- A lamp that doesn't move is cheap even in a room with many models. Its brightness and color can change.
- Something that moves near it costs only its own shadow. If it stops and starts more than twice, its shadow is only
  kept after 30 seconds without a move.
- A light that moves draws everything again for each picture. So does a `light_directional`, because its shadow maps
  follow the viewer.

`r_showShadowCache 1` shows how many lights in view use this.

## Baked light

This is a prototype. `bakeLighting` in the console calculates the light of the level on the graphics card while the game
runs, and forgets it when the level ends. `r_bakedLighting 0` shows the level without it.

| `mobility` | |
| --- | --- |
| `static` | all of its light is baked, also what walls reflect. It costs nothing in the game and can't change. Things that move get its light, but throw no shadow from it |
| `stationary` | the light that walls reflect and the shadows of what doesn't move are baked. The rest is live, so it has highlights, moving things throw shadows, and its color and brightness can change. No more than four of them can overlap with baked shadows |
| `movable` | nothing is baked, and walls don't reflect its light |

- A `light_directional` that is `stationary` keeps all of its shadows live. What walls reflect of it is baked.
- A `light_volume` that isn't `movable` is the light of the sky: it comes from everywhere where nothing is in the way, in
  the whole level. All of it is baked.
- Meshes of a level are `static` unless they have the key `static 0`. Models and entities need `static 1`.
- Large static models have lightmaps. Small ones and everything that moves get their light from a grid of probes. The key
  `baked_light` of a model chooses `lightmap` or `probes`. Lightmaps are more exact, but need space for each copy.
- Surfaces with holes, like leaves, throw no baked shadows.

`bakeLighting 4 128` is a quick preview, with texels of 4 units and 128 rays for each. The default is 2 units and 1024
rays. `testBakedLighting` measures the same view with live, stationary and static lights.

## Finding out what is slow

`r_showLights 1` counts the lights in view, and `2` also draws their boxes. `r_showLightCount 1` colors every pixel by
the number of lights that reach it. `testLight` and `testPointLight` make a light where the player is, for example
`testPointLight 400 brightness 5000 temperature 2700`.

A light costs almost nothing in pixels that it can't reach: outside its radius, outside the cone of a spot light, and
behind a rect. A radius that isn't larger than needed therefore makes a level faster.
