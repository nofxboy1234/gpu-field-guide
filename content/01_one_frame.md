---
title: One Frame, End to End
part: Foundations
order: 1
summary: Follow one frame from CPU scene data through the GPU pipeline to pixels and a presented swapchain image.
sources: RTR ch. 2; LO Hello Triangle, Creating a Window; sokol_app.h, sokol_gfx.h
---

## The short version

A frame is a funnel. Your application turns scene data into a few thousand draw commands, the GPU turns those into millions of fragments, and the merge stage decides which few million colors survive. The CPU orchestrates; the GPU executes a fixed sequence of stages. Once you can name those stages and the cost each one imposes, most rendering advice stops sounding arbitrary.

## The funnel is the whole story

Real-Time Rendering divides the pipeline into four functional stages: application, geometry processing, rasterization, and pixel processing. They run as a pipeline, so the slowest stage sets the frame rate. Chapter 2 is explicit that this is a logical model, not a hardware block diagram. Vendors implement the stages differently, but the data flow is stable.

The data narrows at every step. A scene might submit 2 million vertices. At three vertices per triangle that is about 666,000 triangles. Those triangles are clipped, projected, and rasterized into fragments. A 4K frame is 3840 by 2160, or 8.3 million pixels. With an average overdraw of 1.5, you shade roughly 12.4 million fragments. Vertices become triangles, triangles become covered pixels, and covered pixels become shaded samples. The last number is usually the largest and the most expensive.

::: theory Real-Time Rendering
Chapter 2 describes the pipeline as stages that execute in parallel, each dependent on the previous result. Throughput is set by the slowest stage, so optimizing a stage that is not the bottleneck buys nothing. The book's sandwich-shop analogy is the right mental model: a faster topping station cannot help if the meat station is the limit.
:::

That funnel explains where time goes. Vertex work scales with geometry. Rasterization scales with triangle count and screen area. Fragment work scales with covered samples, which means overdraw, resolution, and shader length. The merge stage scales with the number of surviving fragments and the bandwidth of the render target. Change the resolution and you move the fragment and merge load. Change the model and you move the vertex and triangle load.

## The CPU draws, the GPU renders

The application stage runs on the CPU. It handles input, animation, physics, visibility, and the construction of draw commands. It also decides what not to draw, which is often the highest-leverage work in the frame. Real-Time Rendering puts collision detection, acceleration structures, and culling here. The GPU cannot cull an object that the CPU never submits, and it cannot fix a scene graph that submits the same mesh a thousand times.

The GPU owns geometry processing, rasterization, and pixel processing. The vertex shader transforms positions and passes interpolants. Fixed-function units clip against the view volume, set up triangles, and traverse them. The fragment shader runs per covered sample, and the merge stage applies depth, stencil, and blend state before writing memory.

Communication between the two is the expensive part. A draw call names a pipeline, a set of bindings, and a vertex or index range; it is a command buffer entry, not a function call on the GPU. The CPU writes it, the driver validates and translates it, and the GPU may execute it much later. This asynchrony is why a frame can be CPU-bound while the GPU sits idle, or GPU-bound while the CPU waits at a fence. Real-Time Rendering's Chapter 18 treats the two as separate computers and recommends testing which one is the limit before changing anything.

::: practice LearnOpenGL
LearnOpenGL builds the same split in the open. Creating a Window sets up GLFW and GLAD so that an OpenGL context exists at all. Hello Triangle then creates a VAO and VBO, compiles a vertex and fragment shader, and issues `glDrawArrays(GL_TRIANGLES, 0, 3)`. Every object you draw repeats that pattern: make resources, bind them, set state, draw.
:::

## A frame in sokol: begin, draw, commit

sokol_app owns the window, the event loop, and the callbacks. `sokol_main` returns a `sapp_desc`; `init_cb` runs once after the GPU context exists, `frame_cb` runs once per frame, and `cleanup_cb` tears down. sokol_app does not render. It hands you a drawable surface through `sglue_swapchain()`.

A sokol frame has three moves. `sg_begin_pass` opens a render pass and describes what happens to each attachment: clear it, load it, or don't care. The draws follow: apply a pipeline, apply bindings, apply uniforms, call `sg_draw`. Then `sg_end_pass` closes the pass and `sg_commit` hands the work to the backend. In the default swapchain pass, commit is also where presentation happens.

```c
sg_begin_pass(&(sg_pass){
    .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                               .clear_value = { 0.1f, 0.1f, 0.12f, 1.0f } } },
    .swapchain = sglue_swapchain(),
});
sg_apply_pipeline(pip);
sg_apply_bindings(&bind);
sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &params, .size = sizeof(params) });
sg_draw(0, 3, 1);
sg_end_pass();
sg_commit();
```

That is example 01. The triangle has three vertices with positions and colors, a pipeline with two vertex attributes, and one uniform block holding a 4 by 4 matrix. Nothing is hidden in global state. Compare this with the OpenGL version, where the current program, bound VAO, depth test, and blend mode are ambient state that you must remember to set.

::: sokol sokol_gfx.h
A pass is the unit of render-target binding. `sg_begin_pass` takes either `.swapchain = sglue_swapchain()` or explicit attachment views. A pipeline is the unit of render state: shader, vertex layout, primitive type, culling, depth, stencil, blend, and sample count. Bindings are not sticky across `sg_apply_pipeline`, so apply them again after every pipeline switch.
:::

## Three vocabularies describe the same stages

The mapping is not one-to-one, because OpenGL exposes global state while sokol exposes objects. The useful comparison is at the level of intent.

| Conceptual stage | OpenGL / LearnOpenGL | sokol |
|---|---|---|
| Window and context | GLFW window, GLAD loader | `sapp_desc`, `sokol_main`, `sg_setup` |
| Vertex storage | `glGenBuffers`, `glBufferData` | `sg_make_buffer` |
| Vertex layout | VAO plus `glVertexAttribPointer` | `sg_pipeline_desc.layout.attrs` |
| Shaders | `glCreateShader`, `glLinkProgram` | `sg_make_shader` with a sokol-shdc header |
| Fixed render state | `glEnable`, `glDepthFunc`, `glCullFace` | fields in `sg_pipeline_desc` |
| Bind for draw | `glUseProgram`, `glBindVertexArray` | `sg_apply_pipeline`, `sg_apply_bindings` |
| Uniforms | `glUniformMatrix4fv` | `sg_apply_uniforms` |
| Draw | `glDrawArrays` | `sg_draw` |
| Clear and present | `glClear`, `glfwSwapBuffers` | pass action, `sg_end_pass`, `sg_commit` |

The right column is smaller because sokol collapses state into two objects. A pipeline is immutable after creation. A pass owns its attachments. There is no default framebuffer object to bind and no `glBindTexture`. That reduction is the main reason ports from LearnOpenGL feel like deleting code rather than translating it.

::: warn Draw calls are not free
Each `sg_draw` is cheap on the GPU and potentially expensive on the CPU. The driver must validate state, and the backend must translate the command. Thousands of small draws can leave the GPU starved. The fix is batching or instancing, not a faster fragment shader. Real-Time Rendering's Chapter 18 puts API call overhead among the first things to test when the CPU is the bottleneck.
:::

## The frame is double-buffered

You never draw to the image on screen. The GPU renders into a back buffer while the display scans the front buffer. When the frame is complete, the buffers swap, usually during vertical retrace. This is why a torn image is possible without vsync and why input latency grows with queued frames. Real-Time Rendering covers double and triple buffering in Chapter 2 and returns to it in Chapter 23.

sokol expresses the same idea through the swapchain. `sglue_swapchain()` reports the current back buffer's size, sample count, and formats. The pass renders into it, and `sg_commit` submits. You do not manage the buffers or the swap. If the window resizes, `sapp_width()` and `sapp_height()` report drawable pixels, and the swapchain changes on the next frame.

## How the three sources fit

Real-Time Rendering supplies the model: four stages, a pipeline whose throughput is set by its slowest stage, and a funnel from vertices to fragments. It explains why the stages exist and what each one costs.

LearnOpenGL supplies the concrete OpenGL recipe: create a context, upload a buffer, compile shaders, bind a VAO, set global state, and call `glDrawArrays`. Its code is the reference implementation that most tutorials assume.

sokol supplies the object model that replaces that global state. A pipeline bakes the state, a pass bakes the attachments, and commit submits the frame. What changed is not the pipeline stages but the ownership: sokol makes the implicit state explicit and immutable, so a draw is described completely by the objects you bound.

## If you remember one thing

Every frame is the same funnel: CPU submits, GPU transforms and rasterizes, fragments are shaded, and the merge stage writes the survivors. When a frame is slow, find the widest part of the funnel before changing code.
