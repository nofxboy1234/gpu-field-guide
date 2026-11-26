---
title: Batching, Instancing, Culling, and LOD
part: Performance
order: 17
summary: Cut CPU draw overhead and GPU vertex work with batching, instancing, culling, LOD, and indirect draws.
sources: RTR ch. 18-19; LO Instancing; sokol instancing and indirect draws
---

## The short version

Every draw call costs CPU time before the GPU sees a vertex, and every triangle costs vertex and raster work even if hidden. Batching and instancing reduce calls. Frustum, backface, and occlusion culling remove hidden geometry. LOD and impostors cheapen what remains. Climb that ladder until the frame fits.

## A draw call is a tax the CPU pays

A draw call is not one GPU operation. It is a driver call that validates state, patches the command stream, and eventually hands the GPU a packet. The cost is per call, roughly independent of triangle count, which is why many small meshes lose to one large mesh.

RTR, Chapter 18, cites Wloka's 2003 measurement: drawing two triangles per batch reached about 1/375 of the GPU's peak triangle rate, and the break-even point where the API stopped dominating was around 130 triangles per object. By 2006 that breakpoint was about 510 triangles. In 2003 the advice was 300 draw calls per frame; by 2012 one team's ceiling was 16,000.

State changes sit on top of that. RTR quotes an approximate 2014 NVIDIA OpenGL ordering: render target switch around 60k per second, shader program around 300k, blend mode next, texture bindings around 1.5M, then vertex format, uniform buffer bindings, vertex bindings, and uniform updates around 10M. The numbers are old; the order still holds. Sorting objects by state, called batching, is the direct response.

## Batching and instancing make fewer calls

Static batching merges meshes that share a material and state into one vertex and index buffer. You pay one draw call for the group and the CPU manages fewer objects. The cost is culling precision: one bounding volume covers the batch, so if any part is visible the whole batch is drawn. RTR suggests storing an object ID per vertex if you need to identify pieces later.

Instancing is the better answer when a mesh repeats: one copy of the vertex data, one draw call, and a second stream holding a matrix, a color, or an animation phase per instance.

LearnOpenGL starts with `glDrawArraysInstanced(GL_TRIANGLES, 0, 6, 100)` and indexes a uniform array with `gl_InstanceID`. That hits a uniform size limit quickly, so the real technique is an instanced array: a vertex attribute advanced once per instance rather than once per vertex, configured with `glVertexAttribDivisor(2, 1)`.

::: practice LearnOpenGL
LearnOpenGL's key line is `glVertexAttribDivisor(2, 1)`: divisor 0 advances the attribute per vertex, divisor 1 advances it per instance. That single call converts an ordinary vertex buffer into per-instance data, which is the whole trick behind instanced arrays.
:::

::: sokol sokol_gfx
In sokol the divisor becomes a property of the vertex buffer layout: give the per-instance stream its own `.layout.buffers[]` entry with `.step_func = SG_VERTEXSTEP_PER_INSTANCE` and `.step_rate = 1`, then call `sg_draw(base_element, num_elements, num_instances)`. There is no per-attribute divisor, so per-vertex and per-instance data must live in separate buffer bindings; example 10 (instancing) wires this up.
:::

| | Batching | Instancing |
| --- | --- | --- |
| Draw calls | one per batch | one per mesh |
| Culling | coarse, whole batch | per instance possible |
| Memory | one merged copy | one mesh plus instance data |
| Per-object variation | baked or vertex ID | full, in the instance stream |
| Best for | static scenery, same material | repeated props, foliage, crowds |

## Culling throws work away before the GPU sees it

Backface culling is the cheapest test and the easiest to get wrong. A triangle is backfacing when its screen-space winding flips, or when the dot product of its normal and the vector to the eye is negative. It removes roughly half of a closed mesh, but almost nothing from an interior wall. A mirroring transform with negative scale flips the winding, so a working cull mode starts removing the wrong faces.

LearnOpenGL explains the rule: counter-clockwise is front-facing by default, `glCullFace(GL_BACK)` is the default mode, and `glFrontFace` changes the convention. sokol bakes the decision into the pipeline as `.cull_mode` and `.face_winding`, but its default winding is clockwise, so a port from LearnOpenGL needs `SG_FACEWINDING_CCW`.

Frustum culling tests a bounding volume against six planes. For a sphere, take the signed distance to each plane; if it is less than minus the radius for any plane, skip the sphere. For an AABB, test the positive vertex, the corner farthest along the plane normal. A BVH pays off because a node fully inside the frustum lets you skip its whole subtree.

Occlusion culling asks whether an object is hidden behind other geometry. A hardware occlusion query rasterizes a bounding box against the depth buffer and returns a sample count without writing color or depth. It is asynchronous, with latency spanning hundreds or thousands of triangles, so issue it early and read it a frame later. Conditional draws let the GPU skip the work without a CPU round trip.

Hierarchical Z-buffering generalizes the idea: build a depth pyramid whose coarse levels store the farthest depth in each region, then test a projected box against the coarsest level that covers it. RTR describes using the previous frame's depth, reprojected, because reading current depth stalls the pipeline. That makes the test non-conservative under fast camera motion, which shows up as late popping.

::: theory Real-Time Rendering
Chapter 19 frames culling as a search for the potentially visible set, a conservative prediction of what can contribute. It also warns that culling only pays when something is actually hidden: if everything is visible, every test is pure cost.
:::

sokol_gfx has no occlusion query object. Portable sokol code culls on the CPU and draws the survivors; GPU-driven occlusion needs compute, which the GL backend lacks.

## LOD and impostors spend pixels instead of triangles

A level of detail is a cheaper representation used when an object covers fewer pixels. RTR splits the problem into generation, selection, and switching. Generation is offline simplification: an edge collapse removes one vertex, three edges, and two triangles, and a closed mesh has about twice as many faces as vertices. Selection usually uses projected screen area, because distance ignores field of view and object size.

Switching is where quality is won or lost. A hard switch pops. Hysteresis, a different threshold for increasing and decreasing detail, stops flicker near a boundary.

The extreme case is an impostor: a billboard with a pre-rendered image. It costs two triangles and one texture fetch, and loses the silhouette first. RTR shows a 1.5 million triangle model reduced to 1,100 triangles plus relief-mapped detail, which works because shading hides the simplification better than the outline does.

Sorting interacts with all of this. Draw opaque objects front to back so early-z rejects hidden fragments, transparent objects back to front for correct blending. A pure state sort and a pure depth sort conflict, so most engines sort by state, then by depth within each group.

## GPU-driven drawing moves the decision onto the GPU

The frontier is to stop asking the CPU which meshes to draw. A compute shader tests clusters or triangles against the frustum and depth pyramid, compacts the survivors into a buffer, and writes draw arguments into an indirect buffer. The GPU consumes those arguments without a round trip.

sokol exposes `sg_draw_indirect(buffer, offset)`, and buffers created with `.usage.indirect_buffer` can be filled by a compute pass. The important limit: one call reads exactly one set of arguments, because sokol does not support multi-draw-indirect. You can cull on the GPU, but you still issue one indirect call per draw. On the GL backend there is no compute at all, so check `sg_query_features().compute` before designing around it.

| Symptom | Likely cause | Fix |
| --- | --- | --- |
| CPU main thread pegged, GPU idle | draw call and state overhead | batch by state, instance repeats |
| Frame time flat as triangles drop, rises with object count | per-object CPU cost | merge static meshes, cut object count |
| Culling changes nothing | everything visible or bounds too coarse | hierarchical BVH, cluster-level tests |
| Objects pop in at screen edges | LOD switch with no hysteresis | hysteresis, blend, dither |
| Enabling occlusion culling makes it slower | queries spent on visible objects | query likely occluders, reproject last frame |

## How the three sources fit

RTR supplies the cost model and the caution. Chapter 18 explains why API and state costs are CPU-side driver work, and Chapter 19 covers the culling hierarchy from backface to occlusion to LOD. Neither promises a free win: a test that never rejects anything is a loss.

LearnOpenGL supplies working GL code for two pieces: face culling by winding order, and instancing with `glDrawArraysInstanced` plus `glVertexAttribDivisor`. It does not cover frustum culling, occlusion queries, or LOD, so those come from RTR and your scene structure.

sokol expresses the same ideas through pipeline and layout objects. Cull mode and winding are pipeline fields, instancing is a buffer step function, and indirect draws are a usage flag plus one call. What changed from GL: no global enable for culling, no per-attribute divisor, and no multi-draw-indirect, so a Vulkan-style GPU-driven design needs a different shape.

## If you remember one thing

Make fewer calls, then submit fewer triangles, then make each remaining triangle cheaper. In that order, and measure after each step, because culling and batching both trade one cost for another.
