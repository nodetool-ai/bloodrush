# game2d.vehicle

The [ROOST RC](../../examples/roost/README.md) buggy uses this package for the race, four-post rig, drop and dynamometer. It depends only on `game2d.math3d` and `game2d.physics3d`. It has no track, display, input or browser dependency.

## Step a car

The solver uses metres, seconds, kilograms, radians, newtons and newton metres. The car's local axes are **+Z forward, +X left, +Y up**. Wheel order is **front left, front right, rear left, rear right**. A positive steering command turns left.

```blood
let car=game2d.vehicle.Car.new(game2d.math3d.Vec3 {},0.0,game2d.vehicle.Setup {})
let road=Vec.filled<game2d.vehicle.Ground>(4,game2d.vehicle.Ground {})
let input=game2d.vehicle.Driver {throttle:0.65,steer:0.12}
for i in 0..game2d.vehicle.SUBSTEPS {
    car.step(input,road.slice(0,4))
}
```

`Car.new` takes the ground point below the chassis centre, yaw in radians and the setup. It adds the static ride height. Each `step` advances 1/480 second. Run eight substeps per 60 Hz simulation tick. Provide exactly four contact planes in wheel order. The default plane is stationary at y = 0.

On varied terrain, sample the road under `car.hub_center(i)` before **each** substep. Supply a point on the surface, an upward unit normal, surface velocity, peak grip, rolling resistance and a looseness factor. [Entry.advance](../../examples/roost/race.blood) shows the moving case. The [workshop](../../examples/roost/game.blood) drives the same contacts with vertical ram velocities or a moving belt. For collisions against another rigid body, resolve candidate pairs after advancing all cars. `Car.step` has already integrated the chassis.

## What the simulation tracks

| Component | Model |
| --- | --- |
| Chassis | A 2.92 kg box with a six-degree-of-freedom pose, world velocity and angular velocity. Gravity, aerodynamic drag, rear wing load and ground scrapes act on the body. |
| Corners | Four 155 g unsprung masses, 46 mm travel and a lateral arm arc. Wheelbase is 324 mm, track is 257 mm and nominal tyre radius is 55 mm. |
| Suspension | 440 N/m wheel rate, 16 N·s/m compression, 24 N·s/m rebound, digressive damping, progressive bump stops and 84 N/m anti-roll coupling. Static sag is about 16.3 mm. |
| Tyres | Radial stiffness of 4,150 N/m, progressive compression and contact damping. Slip ratio and angle relax over 24 and 32 mm respectively. Drive and lateral forces share a load-sensitive friction limit. Sliding work heats the tyre. |
| Steering | A rate-limited servo, unequal inside and outside wheel lock, rear toe and camber gain with travel. |
| Drivetrain | A 2,050 KV brushless motor, a 4S 5,000 mAh pack, winding and pack resistance, back EMF, current limits, voltage sag and thermal derating. A 10.2:1 default reduction drives a 46% front split with viscous coupling at the centre and each axle. |
| Flight | Changes in wheel angular momentum react against the chassis. Wheel gyroscopic torque depends on wheel speed and body rotation. |

Supply signed throttle and steering in [−1, 1], brake in [0, 1] and a rear handbrake flag. `Car.setup` can change while the car is running. Use the [game's tuning limits](../../examples/roost/bridge.blood) as the tested range. Wheel travel, rate, load, spring and damping forces, slip, angular speed and temperature are exposed directly on each `Wheel`. Motor telemetry includes current, voltage, charge, torque, RPM, traction cut and temperature.

This is a reduced vehicle model. Each wheel has one suspension coordinate and one spin coordinate. The tyres sample local tangent planes, steering geometry is analytic, battery and thermal models use lumped parameters, and the links in the visual model follow the calculated hubs. Use [the native tests](vehicle_tests.blood) to check sag, load transfer, traction, drop recovery, steering and in-flight pitch when changing the model.

```sh
blood test src/vehicle --timeout 120
```
