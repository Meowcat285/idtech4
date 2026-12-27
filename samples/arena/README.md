# Arena

A small multiplayer game. Players throw glowing shots at each other, and the first one with 10 points wins.

To try it on one computer, start a server and connect a second copy of the game:

```
./build.py run samples/arena -- +set si_map arena +spawnServer
./build.py run samples/arena -- +set ui_name Second +connect 127.0.0.1
```

Attack shoots, and brings a dead player back. TAB shows the scores. Chat, teams and votes are
[console commands](../../docs/Scripting.md#default-rules) for now.

Most of the rules come from `script/Multiplayer.as` of the engine, and the sample only adds what is special about it:

| File | |
| --- | --- |
| `content/maps/arena.level` | the level. Its `settings` choose the rules, such as `scoreLimit` |
| `content/script/ArenaPlayer.as` | shooting, and the color of the players |
| `content/script/ArenaShot.as` | a shot, which moves smoothly on all computers although the server only sends where it started |
| `content/def/` | the player and the shot |
| `content/decls/damage/shot.decl` | the damage of a shot |
| `content/materials/arena/` | materials that take their color from the scripts |

For two teams, add `numTeams 2` to the `settings` of the level. The west side belongs to the red team and the east side
to the blue one. This doesn't need another run of `mapcompiler`.

The level and the models are made by `source/make_content.py`. After changing the level there, run the script and
compile it:

`mapcompiler /path/to/samples/arena arena`
