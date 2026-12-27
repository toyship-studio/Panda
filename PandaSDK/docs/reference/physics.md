# Bodies and joints

A body is a rigid body and at least one collider.

| `rigidbody3dComponent`, `rigidbody2dComponent` | |
|---|---|
| `type` | 0 static, 1 dynamic, 2 kinematic (moved by a script) |
| `fixedRotation` | false |

- A collider on an entity **without** a body joins the body above it: a table is one body with a box on
  every board.
- A body may stand under another one. The simulation moves each on its own; only a joint ties them.

## Colliders

`isSensor` false, `offset`, `density` 1, `friction` 0.5, `restitution` 0, and the shape:

| Key | Shape |
|---|---|
| `boxCollider3dComponent`, `boxCollider2dComponent` | `size` 0.5: from the center to a face |
| `sphereCollider3dComponent` | `radius` 0.5 |
| `capsuleCollider3dComponent` | `radius` 0.5, `halfHeight` 0.5: from the center to the center of a cap, along Y |
| `meshCollider3dComponent` | `mesh` 0 (the one the entity shows), `convex` false. A moving body needs `convex`: the triangles themselves are for static bodies. No `offset` |

## Joints

A joint stands on one entity and names the other: `connectedEntity`. Both have bodies. It keeps the pose
they have at the start. `anchor` and the axes are in the space of its entity; angles are in degrees;
`collideConnected` is false.

| Key | For | Fields |
|---|---|---|
| `revoluteJoint3dComponent` | a door, a knee | `axis` Y, `enableLimit`, `lowerAngle`, `upperAngle`, `enableMotor`, `motorSpeed`, `maxMotorTorque` |
| `prismaticJoint3dComponent` | a drawer, a lift | `axis` X, a spring to `targetTranslation`, `lowerTranslation`, `upperTranslation`, `motorSpeed` (m/s), `maxMotorForce` |
| `distanceJoint3dComponent` | a rope, a spring | `connectedAnchor`, `length` (0 is the one at the start), a spring, `minLength`, `maxLength` |
| `sphericalJoint3dComponent` | a shoulder | `axis` Z, `enableConeLimit`, `coneAngle`, `enableTwistLimit`, `lowerTwistAngle`, `upperTwistAngle` |
| `wheelJoint3dComponent` | a wheel; **it stands on the wheel** and names the chassis | `axis` X, `suspensionAxis` Y, `suspensionHertz` 5, the limits of the travel, `enableSteering`, `enableMotor` |
| `weldJoint3dComponent` | glue that may break | `linearHertz`, `angularHertz`: 0 is rigid |
| `motorJoint3dComponent` | a conveyor, a magnet | `linearVelocity`, `angularVelocity`, `maxVelocityForce`, `maxVelocityTorque` |
| `filterJoint3dComponent` | two bodies that never collide | |
| `revoluteJoint2dComponent`, `distanceJoint2dComponent` | the same in 2D | |

A spring is `enableSpring`, `hertz`, `dampingRatio`. Every field stands in the inspector; copy the values
of a component to see its text.
