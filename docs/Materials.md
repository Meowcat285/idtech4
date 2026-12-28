# Materials

A material says how a surface looks and what it is made of. Materials are [decls](./Decls.md), usually in
`materials/` with one per file:

```
material textures/base/crate {
	model					pbr
	baseColorMap			textures/base/crate.tga
	normalMap				textures/base/crate_local.tga
	roughnessMetallicMap	textures/base/crate_rough.tga
	surfaceType				wood
}
```

`model` selects the material model, which is the shader that calculates the color of the surface. The engine has two,
and projects can [add their own](#your-own-models):

| Model | |
| --- | --- |
| `pbr` | reflects light like the materials of glTF, with roughness and metal |
| `unlit` | always has the same brightness, for lamps, screens, effects and images in GUIs |

Two console commands list all settings with their defaults: `listMaterialModels pbr` for those of a model, and
`listFields material` for those that all materials have. The console also warns about settings that don't exist.

## Settings of `pbr`

| Setting | Default | |
| --- | --- | --- |
| `baseColorMap`, `baseColor` | white | color of the surface. The alpha channel is for holes and transparency |
| `normalMap`, `normalStrength` | flat, 1 | normal map, with the green channel pointing up as in OpenGL and glTF |
| `roughnessMetallicMap` | white | roughness in the green channel and metal in the blue one, as in glTF |
| `roughness` | 1 | from 0, smooth as a mirror, to 1, without highlights |
| `metallic` | 0 | 1 for metal, 0 for everything else |
| `occlusionMap` | white | darker in cracks and corners, where less ambient light gets in. Only the red channel, as in glTF |
| `emissiveMap`, `emissiveColor`, `emissiveStrength` | white, black, 1 | light that comes from the surface. It doesn't light other surfaces |

The images are multiplied with the numbers. An image with metal in its blue channel therefore also needs `metallic 1`.

Metal mostly shows what it reflects. In a level without [probes](#ambient-light-and-reflections), it is almost black
where no light shines on it.

`unlit` has `colorMap`, `color` and `brightness`.

## Settings of all materials

| Setting | |
| --- | --- |
| `blend` | `opaque` (default), `masked` for holes, `translucent`, `add` or `multiply` |
| `alphaTest` | with `blend masked`, the surface has holes where the alpha channel is below this (default: 0.5) |
| `twoSided` | `1` makes it visible from behind |
| `scale`, `rotate`, `scroll` | how often the images repeat, how far they are turned (1 is a full turn), and how far they are moved (1 is their whole size) |
| `clamp`, `nearest` | `1` continues the edges of the images instead of repeating them, and shows their pixels as squares |
| `vertexColor` | `1` multiplies the color with the colors of the vertexes. Decals need it to fade out |
| `visible` | draws nothing while it is 0 |
| `noShadows`, `noSelfShadow`, `noFog`, `noOverlays` | `1` turns these off for the surface |
| `polygonOffset`, `sort` | for surfaces that are in the same place as others, and for those that are drawn in the wrong order |
| `surfaceType` | `metal`, `stone`, `wood`, ... for sounds and effects |
| `solid`, `water`, `ladder`, `playerclip`, ... | what the surface does in the game |

`blend multiply` only works with models that don't need lights.

## Materials that share settings

A material can inherit from another one. It then has all the settings of that one, and lists only what is different:

```
material textures/base/crate_red {
	inherit		textures/base/crate
	baseColor	0.8 0.1 0.1
}
```

The other material can inherit from a third one. When a material changes, those that inherit from it change too.
`description` and `editorImage` aren't inherited, and neither are the settings of materials with stages.

## Numbers that change

A number can also be an expression, which is calculated in each frame. Several of them need commas between them:

```
material textures/base/warning {
	model		unlit
	colorMap	textures/base/warning.tga
	scroll		time * 0.1, 0
	brightness	3 + 1.5 * sinTable[ time * 0.8 ]
}
```

`sinTable[ ... ]` looks up a value in a [table](./Decls.md#tables), which can also be one of your own.

`time` is in seconds. `parm0` to `parm11` are the shader parameters of the entity, and scripts can change them. The
first four are its color. Images in GUIs get their `matcolor` the same way:

```
material guis/button {
	model		unlit
	blend		translucent
	colorMap	guis/button.tga
	color		parm0, parm1, parm2, parm3
}
```

## Ambient light and reflections

Light that bounces off surfaces and reflections of what is nearby both come from probes. A probe is a volume in the
level: an `env_probe` entity with a box of any size, which can also be turned. It captures what is around it when the
level starts, and surfaces inside the box use it:

```
	entity hall_probe {
		id	e13011bf299d65bd
		classname	env_probe
		origin	0 608 144
		probe_radius	384 320 144
	}
```

| Key | Default | |
| --- | --- | --- |
| `probe_radius` | 0 0 0 | half the size of the volume. Reflections line up with walls that are where the box ends. With `0 0 0`, the probe is for every place that no other one has |
| `probe_center` | 0 0 0 | where in the box it captures, if something is in the way in the middle |
| `probe_fade` | 8 | how far the probe still has an effect outside of its box, where it fades into the others |
| `probe_strength` | 1 | how bright its light and its reflections are |

One probe without a size is enough to start with. Volumes for places that look different come after that, and can be
inside of each other, because the smaller one is used where they overlap.

A probe doesn't notice changes. Trigger it when its surroundings look different, for example after a script has turned on the
lights. Players, monsters and other animated models are never captured. The console command `captureProbes` captures
all probes again, and `r_showProbes 1` shows their boxes.

Only materials with a model get ambient light and reflections. `unlit` doesn't need any.

## Your own models

A material model is a file in `shaders/materials/` of the project, written in [Slang](https://shader-slang.org). Its
name is the name of the model. This one is `shaders/materials/stripes.slang`:

```
module stripes;

import material;

public struct Model : IMaterialModel {
	[Help( "Color of every other stripe" )]
	[Color]
	public float3			first = float3( 1.0, 1.0, 1.0 );

	[Help( "Color of the others" )]
	[Color]
	public float3			second = float3( 0.1, 0.1, 0.1 );

	[Help( "Width of two stripes, where 1 is the whole image" )]
	[Range( 0.01, 1.0 )]
	public float			width = 0.25;

	[Help( "Scratches and dirt" )]
	[ColorImage( "_white" )]
	public Texture2D<float4>	dirtMap;

	public void GetSurface( pixel_t pixel, inout surface_t surface ) {
		let stripe = frac( pixel.texCoord.x / width ) < 0.5 ? first : second;

		surface.baseColor = stripe * pixel.Sample( dirtMap ).rgb;
		surface.roughness = 0.5;
	}
};
```

A material uses it like the ones of the engine:

```
material textures/base/barrier {
	model	stripes
	first	1 0.8 0
	width	0.5
}
```

- The struct has to be called `Model`. Its public fields are the settings of the materials, with their defaults.
  They can be `float`, `float2`, `float3`, `float4`, `int`, `bool` and `Texture2D<float4>`.
- `[Help]`, `[Range]`, `[Group]` and `[Label]` are for lists and editors. `[Group( "Dirt" )]` is a heading for the
  setting and all that follow it, and `[Label( "Dirt on top" )]` replaces the name that people see.
- `[Choices( "dots;stripes" )]` gives names to the values of an `int` or an `enum`, starting with 0. A material then has
  one of the names, like `pattern stripes`.
- `[Color]` is for colors, which the shader then gets as linear ones.
- An image needs `[ColorImage]`, `[NormalImage]` or `[DataImage]`, with the image that is used without the setting:
  `_white`, `_black` or `_flat`.
- `GetSurface` says what the surface is like at a pixel. The engine does the rest: light, shadows, fog, animated models
  and blending.
- `[Unlit]` before the struct is for models that don't need lights. They only set `surface.emissive` and `surface.alpha`.

[material.slang](../base/shaders/material.slang) has everything that `pixel_t` and `surface_t` contain.
[pbr.slang](../base/shaders/materials/pbr.slang) and [unlit.slang](../base/shaders/materials/unlit.slang) are the models
of the engine. A project can replace them with a file of the same name.

### Light

A model can also have its own way to reflect light, for example for cartoons. This goes into the struct above:

```
	public override float3 GetLight( surface_t surface, light_t light, float3 toViewer ) {
		let amount = light.Cosine( surface.normal );

		return surface.baseColor * ceil( amount * 3.0 ) / 3.0;
	}
```

`light.Cosine` is how much a surface with this normal gets, also for lights with a shape. The word `override` is needed. The engine calls the function for each light, and multiplies the result with the color
and the shadow of the light.

`GetAmbient` does the same for the light and the reflections of [probes](#ambient-light-and-reflections). This one leaves
out the reflections:

```
	public override float3 GetAmbient( surface_t surface, surroundings_t surroundings, float3 toViewer ) {
		return surface.baseColor * surroundings.GetLight( surface.normal ) * surface.occlusion;
	}
```

### Changes while the game runs

The game loads a shader again when its file is saved, so the change is visible right away. If the shader has a mistake,
the console shows the file and line, and the surfaces keep their last working one. `r_autoReloadShaders 0` turns this
off, and `reloadShaders` loads all shaders again.

Compiled shaders are kept in `shadercache/` in the folder for saved games, so the next start is faster. The game notices
when a shader or something it imports has changed, and compiles it again. The folder can be deleted at any time.
`compileShaders` compiles everything at once, also passes that no material has needed yet. The launcher uses it when it
exports a game.

Surfaces whose model never worked are magenta.

## Materials with stages

Materials without a `model` have the older format of the engine, with stages in braces. It still works, and it is needed
for these:

- fog and other lights
- skies and other cube maps
- particles that fade out where they touch a wall
- mirrors and cameras
- surfaces that are deformed, like flares
