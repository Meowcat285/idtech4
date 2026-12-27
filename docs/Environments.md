# Environments

An environment says how the finished picture of a level looks: how bright it is, how much bright places glow, and its
colors. Environments are [decls](./Decls.md) in `.decl` files in `environments/`. A level selects one in the
`settings` of its [`.level` file](./Levels.md#level-files):

```
environment cellar {
	exposure		-0.5
	bloomStrength	0.8
	tint			1 0.95 0.85
	saturation		0.9
}
```

```
level {
	version	1
	settings {
		environment	cellar
	}
}
```

A level without one gets the defaults. An [`environment_volume`](./Levels.md#brightness-and-colors) selects another one
for a part of the level. The HUD and menus are drawn later, so they don't change.

| Key | Default | Meaning |
|-----|---------|---------|
| `inherit` | | another environment. This one gets all settings from it that it doesn't have itself |
| `exposure` | 0 | how bright the picture is. Each step of 1 doubles the light, and -1 halves it |
| `toneMapping` | `neutral` | what happens to light that is brighter than the screen. `none` cuts it off, `neutral` only changes bright colors, `filmic` has more contrast |
| `bloomStrength` | 0.4 | how much bright places glow. 0 turns it off |
| `bloomThreshold` | 1 | only what is brighter than this glows. 1 is as bright as the screen can be, after `exposure` |
| `bloomSpread` | 0.6 | how far the glow reaches, from 0 to 1 |
| `tint` | `1 1 1` | the picture is multiplied by this color |
| `saturation` | 1 | 0 is black and white, and above 1 colors are stronger |
| `contrast` | 1 | above 1, dark places get darker and bright ones brighter. Medium gray stays the same |

`reloadDecls` shows changes while the game runs. To make a lamp glow, give its [material](./Materials.md) a
`brightness` or `emissiveStrength` well above 1.

Players can turn off the glow with `r_bloom` and the smooth edges with `r_antiAliasing`, also in the settings menu.
