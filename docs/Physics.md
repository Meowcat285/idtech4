# Physics

[Jolt Physics](https://github.com/jrouwe/JoltPhysics) finds out what collides, and moves most things:

| | |
| --- | --- |
| Moveable entities, debris, broken glass | Jolt moves them |
| Ragdolls, chains, vehicles | Jolt moves them |
| Projectiles | they fly by themselves, and Jolt finds what they hit. They hit the detailed models of characters |
| Players and AI | they decide how fast they want to go, and Jolt finds how far they get, up steps and along walls |
| Lifts, doors and other movers | they follow their path, and Jolt finds what they push |

## Trying it

`./build.py run samples/physics` starts [a level](../samples/physics/README.md) with stacks, ramps, dominoes and a lift. It
prints where everything ended up to the console.

## Moveable entities

`idMoveable` entities are falling objects. Their shape is made of convex pieces, so a table can have legs with space
between them. The [test level](../samples/physics/README.md) has two tables and an arch.

- **Brushes, meshes and volumes:** each brush, convex mesh or volume of the entity is a piece.
- **Models:** each closed convex part of the model is a piece. If some of its materials have the surface flag `collision`,
  only those parts count. The key `clipmodel` can name another model for the shape.

A piece can have up to 64 corners, and up to 32 on one face. Pieces can touch, but where they overlap, the weight counts
twice. If a part of a model has a hole, a dent, or faces that point inwards, a box takes its place, and a warning in the
console names the entity.

These keys matter the most:

| Key | Default | |
| --- | --- | --- |
| `mass` | `20` | in kilograms, without it, the size and `density` decide |
| `friction` | `0.5` | how much it resists sliding, from `0` for ice to `1` for rubber. At `0.5`, it starts to slide on slopes steeper than about 27 degrees |
| `bouncyness` | `0.6` | how much of its speed is left after it hits something |
| `nodrop` | `0` | `1`: stays where it is in the map until something touches it. Otherwise it's put on the floor below at the start |
| `init_velocity` | `0 0 0` | speed at the start |

**`friction` has changed**, and so have `contact_friction` of debris and `friction` of breakable glass: it was a value without a unit before, with a default of `0.05`. Multiply an old value by about 10.

The editor's list of fields shows all of them.

## Ragdolls

An `articulatedFigure` declaration describes the bodies of a ragdoll and the joints between them.
`samples/physics/content/def/physics_ragdoll.decl` is a complete example. Two things are easy to miss:

- The model needs an animation called `af_pose`. Any animation in which it stands still works.
- The first body has to use the joint `origin`.

`idAFEntity_Generic` entities are ragdolls from the start. Characters have the name of the declaration in their key
`ragdoll` and turn into one when they die.

Fixed, ball and socket, universal, hinge, slider and spring joints all work with Jolt, also with limits, friction and
`selfCollision`. A joint that starts outside of its limits returns to them more slowly than before, without a jolt.

With `mod both` or `mod position`, bodies now move their joints to the right place. Before, the parts of the model came apart
as soon as the figure turned.

In multiplayer, the server doesn't send ragdolls in the map to the clients. That hasn't changed.

**The fields `frictionDirection` and `contactMotorDirection` of a body are gone.** They were for vehicles, which have wheels
for that now. A declaration that still has them gets a warning about an unknown key.

`af_showBodies`, `af_showConstraints` and other cvars that start with `af_` show what a ragdoll is made of.

## Vehicles

An `idAFEntity_Vehicle` is an articulated figure on wheels, with any number of them. The declaration of the figure only
describes the car itself. The wheels aren't bodies: each is a spring below its joint in the model, with a motor and brakes.
`samples/physics/content/def/physics_car.decl` is a complete example.

| Key | Default | |
| --- | --- | --- |
| `wheelJoints` | | joints of the wheels in the model, separated by spaces |
| `steeringJoints`, `rearSteeringJoints` | | those of the wheels that steer, and that steer the other way |
| `drivenJoints` | all | those with a motor |
| `steeringWheelJoint`, `eyesJoint` | | joint of the steering wheel, and where the driver sits |
| `wheelRadius`, `wheelWidth` | `16`, `8` | size of every wheel |
| `wheelFriction` | `1` | grip of the tires |
| `suspensionUp`, `suspensionDown` | `8`, `10` | how far a wheel can move up and down from where it is in the model |
| `suspensionDamping` | `0.5` | from `0`, where the car keeps swinging, to `1` |
| `maxSpeed` | `600` | in units per second, where the motor stops pushing |
| `acceleration`, `braking` | `300`, `800` | in units per second squared |
| `maxSteerAngle`, `steerSpeed` | `30`, `120` | in degrees, and in degrees per second |
| `smoke_vehicle_dust` | | particle for dust behind the wheels |

A player who looks at a vehicle gets in with E (`_impulse40` in `default.cfg`) and gets out with it again. Forward, backward, left and right
drive, and jump is the hand brake. Scripts drive with `vehicle.Drive( throttle, steering )`, both from `-1` to `1`, until
they call it again, and read the speed with `vehicle.GetSpeed()`.

**This replaces** `idAFEntity_VehicleSimple`, `idAFEntity_VehicleFourWheels` and `idAFEntity_VehicleSixWheels` with their
separate keys for each wheel, and the cvars that started with `g_vehicle`. Every vehicle has its own settings now.

In multiplayer, the server doesn't send vehicles to the clients, like ragdolls.

## Players and AI

Walking, stairs, slopes, jumping, swimming and ladders work as before, with the same settings: `pm_stepsize`, `pm_jumpheight` and
the others for players, and the keys of the AI for monsters. Three things are different:

- Players push `idMoveable` entities with limited strength. Light ones move along, a crate of 150 kilograms is pushed a bit
  slower than before, and one of 1000 kilograms stays where it is. `PM_PUSHFORCE` in `Physics_Player.cpp` is the limit.
- Monsters walk up ramps at the same speed at every update rate. At 250 updates per second, they ran up much faster before.
- Players always notice when they are in water. Before, they missed it in some places, depending on how the level was
  divided when it was compiled.

In multiplayer, clients predict the movement of their player with the same code as the server.

## Update rates

The game runs at 30 to 250 updates per second. Moving things are calculated in steps of at most 1/120 of a second, so
a stack that stands at one rate also stands at the others. Things that bounce or tumble for a long time still don't
end up in exactly the same place at different rates.

Jolt is built with its option to give the same results on every kind of computer. That isn't a promise for the whole
game yet, because the engine's own code around it isn't built that way.

## C++

- `gameLocal.clip` finds what is in the way of something, or what touches it.
- `idPhysics_RigidBody` moves on its own, like a projectile, until `SetSimulated( true )` hands it to Jolt. `idPhysics_AF`
  always moves with Jolt.
- `gameLocal.characterMovement.Move` moves a character for one frame and returns what it hit, see
  `neo/game/physics/CharacterMovement.h`.
- `idCollisionModelManager::AllocPhysicsWorld` makes a separate world, see `neo/cm/PhysicsWorld.h`.
