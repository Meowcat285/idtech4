# Physics

A test level for physics, which also works as a playground. After a second, everything in it starts to move:

- crates with little, medium and much friction on a ramp
- a tower that has to stay
- a wall of crates, and a heavy ball that flies into it
- crates that bounce not at all, a bit and a lot
- a row of dominoes
- a small box with 4000 units per second, which must not get through a thin wall
- two crates on a lift
- a barrel that explodes next to a window, for debris and broken glass
- barrels and crates to push around

`./build.py run samples/physics` runs it. After 12 seconds, it prints to the console where everything is.

`physics_jolt 0` and then `map physics` in the console show the same with the original code of id Tech 4, and
`physics_jolt 1` goes back to Jolt. See [docs/Physics.md](../../docs/Physics.md).

To see that it's the same at other rates, start it with
`./build.py run samples/physics -- +set com_engineHz 30`.

| File | |
| --- | --- |
| `content/maps/physics.as` | starts everything and prints the results |
| `content/def/player.def`, `content/guis/hud.gui` | the player with a HUD that shows which physics are used |
| `source/make_map.py` | makes the map. Run `mapcompiler /path/to/samples/physics physics` after changing something |
