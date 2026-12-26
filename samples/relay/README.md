# Relay

A small sample project. Find three power cores to open the gate, then start the relay behind it.

`dhewm3 +set fs_project /path/to/samples/relay`

Everything is made for this sample. The game logic is only in scripts:

| File | |
| --- | --- |
| `Relay.idproject` | the project file |
| `content/maps/relay.script` | the rules of the map: lift, gate and ending |
| `content/script/core.script` | the power core, a kind of entity that only exists in this project |
| `content/def/relay_core.def` | connects that script to an entity that can be placed in maps |
| `content/def/player.def` | gives the player of the framework a HUD |
| `content/guis/hud.gui` | the HUD |

The map, textures and sounds are made by `source/make_content.py`. After changing the map there,
run the script and compile the map:

`dhewm3 +set fs_project /path/to/samples/relay +dmap relay +quit`
