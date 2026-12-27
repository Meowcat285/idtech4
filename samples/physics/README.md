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
- somebody who falls down the stairs, and three more who fall on top of each other
- a crate that hits a hanging chain
- two tables and an arch, which are made of several pieces. A box flies through the arch, and another one stands below a
  table
- barrels and crates to push around
- a character that walks over steps and a ramp, and back
- a car that drives over bumps and a ramp, turns around and comes back, and one that is parked on a slope. Look at one
  up close and press E to get in or out
- a pool for swimming, with a ladder to climb

`./build.py run samples/physics` runs it. After 12 seconds, it prints to the console where everything is, and how far
the joints of the ragdolls came apart at most. It also prints how far the character has walked, and
where the cars are.

To see that it's the same at other rates, start it with
`./build.py run samples/physics -- +set com_engineHz 30`. [docs/Physics.md](../../docs/Physics.md) explains how to use physics
in a project.

| File | |
| --- | --- |
| `content/maps/physics.level` | where the prefabs are in the level |
| `content/maps/physics/` | a prefab for each part of the test, such as the stairs, the tower and the lift |
| `content/prefabs/` | the crate and the barrel, which several of those use |
| `content/maps/physics.as` | starts everything and prints the results |
| `content/def/player.decl`, `content/guis/hud.gui` | the player with a HUD that explains how to drive |
| `content/def/physics_ragdoll.decl` | the bodies and joints of the ragdolls |
| `content/def/physics_walker.decl`, `content/script/PhysicsWalker.as` | the character that walks around |
| `content/def/physics_car.decl` | the car |
| `source/make_models.py` | makes the models of the ragdolls, the character, the car and the round table |
| `source/make_map.py` | makes the level and its prefabs. Run `mapcompiler /path/to/samples/physics physics` after changing something |
