# Sponza

A test level for [baked light](../../docs/Lights.md#baked-light): the atrium of Sponza palace, a model that many programs use
to compare how they calculate light. It isn't in the repository, so it has to be downloaded once (76 MB):

```
python3 samples/sponza/source/get_sponza.py
./build.py run samples/sponza
```

`bakeLighting 4 128` in the console then bakes the light, and `r_bakedLighting 0` shows the difference. The sun is a
stationary light, so its own light is live and only what the walls reflect is baked. The sky and the four lamps in the
arcades are static.

The whole building is one model with 262,000 triangles. The engine makes the coordinates for its lightmaps.

The model is by Frank Meinl at Crytek, from 2010, after the original by Marko Dabrovic. This version is from Morgan McGuire's
[Computer Graphics Archive](https://casual-effects.com/data). It was "donated to the public for radiosity", but has no
clear license, so please don't use it in a game.

`source/make_level.py` makes the level.
