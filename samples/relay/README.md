# Relay

A small sample project. Find three power cores to open the gate, then start the relay behind it.

`meowTech4 +set fs_project /path/to/samples/relay`

Everything is made for this sample. The game logic is only in scripts:

| File | |
| --- | --- |
| `Relay.idproject` | the project file |
| `content/maps/relay.level` | the level, a list of prefabs. They are in `content/maps/relay/`: one for each room, and `powered` with the lights that the script enables at the end |
| `content/prefabs/` | a power core and a lamp, which are in the rooms several times |
| `content/maps/relay.as` | the rules of the map: lift, gate and ending |
| `content/script/RelayCore.as` | the power core, a kind of entity that only exists in this project |
| `content/def/relay_core.decl` | connects that script to an entity that can be placed in maps |
| `content/def/player.decl` | gives the player of the framework a HUD |
| `content/guis/hud.gui` | the HUD |

The map, prefabs, models, textures and sounds are made by `source/make_content.py`. After changing the map there,
run the script and compile the map:

`mapcompiler /path/to/samples/relay relay`
