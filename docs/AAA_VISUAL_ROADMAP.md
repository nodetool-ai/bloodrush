# Skyward 3D visual roadmap

## Art direction

Aim for a high-end, stylized AAA look that preserves [Skyward’s](../examples/skyward/README.md) faceted silhouettes, bright palette and procedural scenery. Keep the courier, crystals and landing edges readable through every jump.

Prioritize **HDR, ambient occlusion, volumetric atmosphere, dynamic vegetation, improved shadows and material variation**. These changes can improve the existing course before a larger investment in models and animation.

## Implementation status

All five phases have an initial implementation in [Skyward](../examples/skyward/README.md).
The techniques and estimates below describe the original plan. They are not measured development times.

| Phase | Working in the engine | Scope and remaining work |
|---|---|---|
| 1 · Lighting and display | Linear RGBA16F scene, two stabilized sun shadow cascades, horizon-based ambient occlusion, bloom, tone mapping and color grading | AO uses the visible depth buffer. The output is SDR. |
| 2 · Materials and assets | GGX shading, anisotropic highlights, sky probe, procedural and uploaded texture maps, parallax, eight local lights, glTF import | One glTF triangle primitive and one buffer. Materials are assigned separately. Grass and leaves use screen-space RGB diffusion and transmission. Skin scattering remains open. |
| 3 · World | Cloud volume, shadowed fog, changing sun and cloud cover, dense grass, wind, falling petals, birds, ruined aqueducts, flowing water and spray | Water uses animated geometry shading. Blood places particles and the GPU adds wind. There is no general particle simulator or fluid solver. |
| 4 · Animation | Linear blend skinning, quaternion interpolation, clip blending, root displacement, two-link IK, constrained scarf ribbons | Metal compute skinning uses synchronous readback with a CPU fallback. The procedural courier plants its feet, banks into turns, tracks its target and absorbs landings. Scarf cloth twists and bends. Collision and jump timing remain physics-driven. |
| 5 · Indirect lighting and speed | Reflective shadow map bounce, screen-space color bleed and reflections, temporal reprojection, camera frustum culling, solid-box occlusion, grass and terrain LOD, hardware ray-traced diffuse GI | One bounce from terrain, masonry, trees and large static props on supported GPUs. Meadow and rock LOD keeps full-detail shadows. Temporal filters use camera motion only. |

The [Metal frame pipeline](../src/metal/render3d.inc) first renders shadow maps and records reflected flux in the near cascade. The [surface shader](../src/metal/shaders3d.inc) evaluates lighting and atmosphere in a forward pass. [Post-processing](../src/metal/post3d.inc) reconstructs positions from depth, resolves temporal history, extracts bloom and grades the image. HUD geometry draws last. The proposed diagram below shows the original design.

### Editing and physics

The [course editor](../examples/skyward/editor.blood) supports selection,
insertion, removal, resizing, undo, redo, pilot testing and live JSON reload
for 2–14 islands. The [Ridge course](../examples/skyward/ridge.json) exercises
the extended layout with ten islands and eight crystals.
The [rigid-body solver](../src/physics3d/rigid.blood) adds spinning spheres,
oriented boxes, distance joints and triangle contacts for the bell, ball and crate.
General scene graphs, arbitrary convex hulls and continuous rigid collisions remain open.

### Measured capture

A 550-frame 1600 × 900 cinematic capture with ray tracing on the development Mac measured **5.99 ms median** and **8.77 ms at the 95th percentile** for GPU command buffers. This excludes CPU simulation, readback and video encoding. The pilot reached the gate after 476 ticks with five crystals and zero falls. The capture held the final image for the remaining frames.

## Technique priorities

| Technique | Impact | Effort | What it adds |
|---|---:|---|---|
| Physically based rendering (PBR) | 5 | Medium | Consistent material response to light |
| Texture mapping and normal maps | 5 | Medium | Fine surface detail without extra geometry |
| Global illumination | 5 | High | Bounced light and color bleeding |
| Ground-truth or screen-space ambient occlusion (GTAO or SSAO) | 5 | Medium | Shading in creases and where objects meet |
| Volumetric fog and light shafts | 5 | Medium | Visible sunlight through mist |
| High dynamic range (HDR) rendering and tone mapping | 5 | Medium | Highlight detail and exposure control |
| Cascaded shadow maps | 4 | Medium | Detailed nearby shadows and broader distant coverage |
| Screen-space reflections | 4 | High | Reflected scenery on water and polished surfaces |
| Bloom and cinematic post-processing | 4 | Low | Glow around bright highlights and a cohesive palette |
| Skeletal animation and skinning | 5 | High | Deforming characters and reusable motion clips |
| GPU particles and environmental effects | 4 | Medium | Dust, spray, sparks and drifting petals |
| Procedural vegetation and wind | 4 | Medium | Dense foliage that moves with the weather |
| Temporal anti-aliasing (TAA) | 4 | High | Less shimmer on grass and distant edges during motion |
| Depth of field and motion blur | 3 | Medium | Selective focus and a stronger sense of speed |
| Level of detail (LOD) and occlusion culling | 4 | High | More visible detail within the frame budget |
| Hardware ray tracing | 4 | Very high | Additional options for shadows, reflections and indirect light |

## Materials

Add UV coordinates and tangent frames to the mesh format. Start with a PBR material that can represent stone, weathered metal, fabric, bark and water.

- **Albedo** supplies the base surface color.
- **Normal maps** add small-scale variations in surface orientation.
- **Metallic and roughness maps** control the character and spread of reflections.
- **Ambient occlusion maps** capture fine cavities in authored assets.
- **Emissive maps** let individual areas of a mesh glow, such as markings on the sun gate.

Add specialized shading where the artwork calls for it. Subsurface scattering can soften skin and leaves. Anisotropic reflections can suggest brushed metal or woven fabric. Parallax occlusion mapping can give deep cracks in stone an apparent depth.

## Lighting

Lighting is the strongest candidate for an early visual improvement. Use the same camera positions and animation ticks to compare changes.

- Use **image-based lighting** for sky reflections and environmental fill.
- Add **global illumination** so sunlight bouncing off grass and rock colors nearby surfaces.
- Combine **contact shadows** under feet and small props with **GTAO** around intersecting surfaces.
- Use **volumetric lighting** to reveal shafts of sunlight between islands.
- Add **dynamic point and spot lights** for local sources such as crystals and the gate.
- Split the camera range into **shadow cascades** to preserve detail close to the player while covering distant islands.

## Proposed frame pipeline

The order below is a starting point for the Metal renderer. Keep the HUD outside the cinematic passes so the timer, crystal count and controls remain sharp.

```text
Scene
  ↓
Visibility and LOD selection
  ↓
Shadow maps
  ↓
Depth and geometry pass
  ↓
Ambient occlusion
  ↓
PBR lighting and global illumination
  ↓
Reflections
  ↓
Sky and volumetric atmosphere
  ↓
Transparent objects and particles
  ↓
Temporal anti-aliasing
  ↓
HDR bloom
  ↓
Depth of field and motion blur
  ↓
Tone mapping and color grading
  ↓
HUD
```

## Environmental detail

| Area | Direction for Skyward |
|---|---|
| Grass and trees | Animate thousands of grass blades, sway tree canopies and scatter falling petals in a shared wind field. |
| Clouds and water | Build a volumetric cloud ocean below the course. Let waterfalls disappear into mist and spray. |
| Rock surfaces | Break up the cliff faces with fractured stone and patches of moss. |
| Air | Catch sunlight on drifting dust and pollen. |
| Horizon | Layer distant ruins and mountain ranges to give the islands a stronger sense of scale. |
| Wildlife | Add birds and other ambient wildlife along routes that leave the jump path clear. |
| Weather | Vary cloud cover, light direction and color with weather and time of day. |

## Character animation

1. Import glTF 2.0 models, skeletons, skin weights and animation clips.
2. Implement skeletal animation and skinning. Blend idle, run, takeoff, airborne and landing clips through a state machine.
3. Use inverse kinematics (IK) to align feet with landing surfaces.
4. Add secondary motion for hair and clothing. Start with the courier’s scarf, then evaluate cloth simulation.
5. Support animation-driven movement where appropriate. Keep the fixed-step controller and replay tests authoritative for jump timing and collision.

## Implementation phases

| Phase | Deliverable | Single-engineer estimate |
|---|---|---:|
| 1 | HDR, bloom, tone mapping, GTAO and improved shadows | 1–2 weeks |
| 2 | PBR, textures, glTF import and environment lighting | 2–3 weeks |
| 3 | Volumetric clouds, vegetation, water and particles | 2–4 weeks |
| 4 | Skeletal animation, blending and IK | 2–4 weeks |
| 5 | Global illumination, reflections, TAA and optimization | 4–8 weeks |

The estimates cover initial implementations on macOS Metal. They exclude production art and extensive optimization. The original estimates exclude the optional hardware ray tracing pass.

## Visual review

Use the [scripted playthrough](../examples/skyward/README.md#build-and-verify) for repeatable comparisons. Capture the start, a midair view and the gate with the same build settings before and after each change.

```sh
scripts/build-skyward.sh
build/skyward --capture build/start.png
build/skyward --capture build/jump.png --ticks 205
build/skyward --capture build/gate.png --ticks 469
build/skyward --showcase
```

Check foot contact, the visibility of the next landing, highlight detail on the crystals and separation between islands in the mist. Review the moving camera for shadow shimmer, ghosting and sudden LOD changes. Record GPU frame time alongside the captures to track the cost of each effect.
