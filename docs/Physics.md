# Physics

[Jolt Physics](https://github.com/jrouwe/JoltPhysics) finds out what collides, and moves crates, barrels and other
`idMoveable` entities. Replacing the original code happens in steps:

| | |
| --- | --- |
| Collision detection, for everything including players, AI and projectiles | Jolt |
| Moveable entities, including exploding barrels | Jolt |
| Debris and broken glass | Jolt |
| Projectiles | the original code moves them, Jolt finds what they hit. It also stays like that, because they hit the detailed models of characters |
| Players, AI, movers and ragdolls | the original code moves them, Jolt finds what they hit |

Until everything uses Jolt, `physics_jolt 0` in the console brings the original code back for comparing them. Load the map
again after changing it, for example with `map start`.

## Trying it

`./build.py run samples/physics` starts [a level](../samples/physics/README.md) with stacks, ramps, dominoes and a lift. It
prints where everything ended up to the console.

`compareCollision` in the console runs thousands of random tests on the current map with both and counts the differences.
A few differences are expected, mostly by rounding at edges.

## Moveable entities

`idMoveable` entities are falling objects with a brush or a model as their shape, which has to be convex and can have
up to 32 edges. These keys matter the most:

| Key | Default | |
| --- | --- | --- |
| `mass` | `20` | in kilograms, without it, the size and `density` decide |
| `friction` | `0.5` | how much it resists sliding, from `0` for ice to `1` for rubber. At `0.5`, it starts to slide on slopes steeper than about 27 degrees |
| `bouncyness` | `0.6` | how much of its speed is left after it hits something |
| `nodrop` | `0` | `1`: stays where it is in the map until something touches it. Otherwise it's put on the floor below at the start |
| `init_velocity` | `0 0 0` | speed at the start |

**`friction` has changed**, and so have `contact_friction` of debris and `friction` of breakable glass: it was a value without a unit before, with a default of `0.05`. Multiply an old value by about 10.

The editor's list of fields shows all of them.

## Update rates

The game runs at 30 to 250 updates per second. Moving things are calculated in steps of at most 1/120 of a second, so
a stack that stands at one rate also stands at the others. Things that bounce or tumble for a long time still don't
end up in exactly the same place at different rates.

Jolt is built with its option to give the same results on every kind of computer. That isn't a promise for the whole
game yet, because the original code around it doesn't have such an option.

## C++

- `gameLocal.clip` works like before, with either code behind it.
- `idPhysics_RigidBody::SetSimulated( true )` hands an object to Jolt. Objects without it move on their own like before.
- `idCollisionModelManager::AllocPhysicsWorld` makes a separate world, see `neo/cm/PhysicsWorld.h`.
