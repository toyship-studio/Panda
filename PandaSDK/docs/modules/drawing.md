# Drawing from a system

Two hooks draw. They are called for every view of the world, also when it does not run.

```cpp
void submit(World &world, Renderer3D &renderer, const glm::vec3 &camera, const glm::mat4 &viewProj) {
    glm::mat4 model(1.f);
    renderer.submit(entityId, model, mesh, material); // the id is for a click in the editor
}
```

| Hook | For | Passes |
|---|---|---|
| `submit` | what is solid | the scene, the shadows, the picking |
| `submitBlended` | what one sees through: smoke, haze | the scene only, after everything solid |

| `Renderer3D` | |
|---|---|
| `submit(id, model, mesh, material)` | one mesh: yours (`RuntimeMesh`) or an asset |
| `submitInstanced(model, mesh, material, instances, layout, count)` | thousands of the same |
| `submitParticles(mesh, material, values, records, count)` | particles |
| `getMode()` | which pass it is: `DEFAULT`, `SHADOW_DEPTH`, `IDS`, `GEOMETRY_ONLY` |

- The scene pass comes first. What follows the camera moves there, and the other passes draw the same.
- `collectOccluders` and `occluderVersion` make a thing darken what is under it, as the crowns of trees do.
