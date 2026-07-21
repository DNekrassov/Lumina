# Plan: OpenGL Graphics Engine (C++) — Architecture & Feature Roadmap

## Context

Build a 3D graphics engine in C++ on the OpenGL API as a **learning/portfolio-depth** project, in its
own **standalone repo/workspace** (not a subtree of any existing project). The goal of *this* plan is
architecture + feature scoping, not implementation.

Design philosophy for this rewrite: **everything is purpose-built for this engine.** No code is carried
over from prior work; where a concept resembles something built before, we design the version this engine
actually needs. This freedom is used to *prune and rethink*, not just rename — see the decisions baked in
below (generational handles, no singletons, no v1 plugin loader, no general job system in core).

Locked choices:
- **Aim:** Learning depth — build the interesting core yourself; buy only solved/boring parts
  (windowing, image/model/font decode, debug UI).
- **Content:** 3D scene core with a 2D overlay layer (HUD/sprites/text) composited on top.
- **GPU access:** Abstract OpenGL behind a **Render Hardware Interface (RHI)** so nothing above it touches
  `gl*` directly, and a second backend (Vulkan) can slot in later.
- **v1 renderer:** Forward rendering + basic lighting (Blinn-Phong: directional + point). Shadows, PBR,
  deferred, post-processing are staged *later options*, not v1 core.

The load-bearing invariant: **only files under `rhi/backends/gl/` may include an OpenGL header.**
Everything above the RHI is backend-agnostic. Enforce it with a CI grep.

Decided: project name **lumina**, location **`~/projects/lumina`** (a fresh standalone repo, verified
outside `~/git` so it is not nested in the ILRD monorepo).

---

## Step 0 — Workspace bootstrap (do this FIRST, before any engine code)

The immediate scope is to create the new standalone VSCode workspace and nothing more. Concretely:

1. `mkdir -p ~/projects/lumina` and `git init` inside it (standalone repo).
2. Create the module directory tree from **Proposed directory structure** below, with `.gitkeep`
   placeholders so empty `include/`/`src/` dirs are tracked.
3. Seed root files:
   - `.clang-format` — LLVM base, 4-space indent (matches your existing style).
   - `.gitignore` — build output (`build/`, `bin/`, `*.o`, CMake cache, etc.).
   - `CMakeLists.txt` — top-level skeleton: `project(lumina CXX)`, C++17/20, adds `engine/` subdirs
     and `sandbox/` (targets can be empty stubs for now).
   - `README.md` — one-paragraph description + build steps placeholder.
   - `docs/architecture.md` — a copy of this plan so it lives with the project.
4. `lumina.code-workspace` — a VSCode workspace file pointing at the repo root.
5. Initial commit (`chore: bootstrap lumina workspace`).

After this, **you open `~/projects/lumina` (or the `.code-workspace`) as the new VSCode workspace**, and
we continue engine work from there — no engine subsystem code is written in this step.

---

## Architecture — layered, bottom-up

Each layer depends only on layers below it. This is the modularity/maintainability backbone.

```
┌───────────────────────────────────────────────────────────────┐
│ 8. Application   (Engine owns subsystems; LayerStack; main loop)│
├───────────────────────────────────────────────────────────────┤
│ 7. Editor        (dockspace, viewport RT, hierarchy/inspector, │
│                   picking, gizmos — GL-free, ImGui/ImGuizmo)   │
├───────────────────────────────────────────────────────────────┤
│ 6. 2D overlay    (SpriteBatch, Text, ortho pass)               │
├───────────────────────────────────────────────────────────────┤
│ 5. Assets        (ResourceManager, async decode, upload queue) │
├───────────────────────────────────────────────────────────────┤
│ 4. Scene         (SceneGraph, Transform, Camera, Lights)       │
├───────────────────────────────────────────────────────────────┤
│ 3. Renderer      (ForwardRenderer, Material, RenderQueue, Mesh)│
├───────────────────────────────────────────────────────────────┤
│ 2. RHI           (IDevice/IBuffer/ITexture/IShader/IPipeline)  │
│                  backends/gl/  ← ONLY place that #includes GL  │
├───────────────────────────────────────────────────────────────┤
│ 1. Platform      (IWindow[GLFW], Input, FileSystem, Clock)     │
├───────────────────────────────────────────────────────────────┤
│ 0. Core          (Math, Log, Assert, Handle<T> slot-map, Event)│
└───────────────────────────────────────────────────────────────┘
Subsystem wiring: explicit ownership by Engine + passed-down context. No global singletons.
```

### Layer 0 — Core
- **Math library** (`vec2/3/4`, `mat3/4`, `quat`, TRS transform, projection helpers), hand-rolled with a
  glm-compatible API so glm stays a drop-in fallback. High learning value, compact.
- **Generational handle + slot-map** (`Handle<T> = {index, generation}` over a pool). This is how *all*
  GPU/engine resources are referenced: cache-friendly, stable across reallocation, and detects
  use-after-free (stale generation) instead of relying on refcounts. Lifetime is owned by the pool.
- Logging, assertions, a lightweight event/observer bus, `Clock`/time types.

### Layer 1 — Platform
- `IWindow` interface + **GLFW** backend (window, GL context, swap, vsync) — behind an interface for the
  same reason as the RHI.
- `Input` (keyboard/mouse/scroll; gamepad later), `FileSystem`/asset-path resolution.

### Layer 2 — RHI (the keystone)
- **Interfaces:** `IDevice`, `IBuffer`, `ITexture`, `IShaderProgram`, `IPipeline` (blend/depth/raster
  state + shader), `IRenderTarget`/framebuffer, `ICommandContext`, plus format/topology/state enums.
- **Descriptor structs** (`BufferDesc`, `TextureDesc`, `PipelineDesc`) → `device->create...()` returns
  **handles** (Layer 0 slot-map). Data-in, handle-out; no raw GL exposed above this layer.
- **GL backend** (`backends/gl/`): concrete `GLDevice` etc. targeting **OpenGL 4.5 Core + DSA** (Linux,
  no macOS 4.1 cap) — Direct State Access, debug callback, UBOs/SSBOs. Uses **glad** to load GL.
- **Backend selection = compile-time / small factory registry** in v1 (no dynamic `.so` loading yet).
- **Keep the RHI thin in v1:** descriptor-based resource creation + a simple immediate-style context.
  Do *not* build bindless/multithreaded command buffers yet — add that only when a 2nd backend or GPU-
  driven rendering demands it. (Over-abstraction is the main risk here; this is the mitigation.)

### Layer 3 — Renderer
- `ForwardRenderer`: per frame, collect visible objects → sort into a `RenderQueue` → bind pipeline/
  material → draw via RHI.
- `Camera` (view/projection; perspective + ortho). `Mesh` (vertex/index buffers via RHI handles).
- **Material system:** shader + typed parameters + texture bindings, packed into a UBO.
- **Lighting:** directional + point lights (Blinn-Phong), passed via a lights UBO.

### Layer 4 — Scene
- **Purpose-built scene graph:** `Node` with parent/children + `Transform` (TRS, cached world matrix,
  dirty-flag propagation down the hierarchy). Node kinds: `MeshNode`, `LightNode`, `CameraNode`.
- (ECS is offered as a *later option/alternative*, not v1 — a scene graph is the simpler, more teachable
  fit for a forward renderer at this scope.)

### Layer 5 — Assets / Resources
- `ResourceManager`: cache + dedup keyed by path, resources referenced by Layer-0 handles. Owned by the
  `Engine`, passed to whoever needs it (no singleton).
- **Async loading, minimal:** decode files (image/model) on a small load-worker (or `std::async`), then
  push GPU-upload work onto a **main-thread upload queue** drained each frame — because the GL context is
  single-threaded, decode-off-thread / upload-on-thread is mandatory. (A general job system is a *later
  option*, not core.)
- Loaders (buy): `stb_image` (textures), `tinygltf`/`cgltf` (glTF models), `stb_truetype` (fonts).
- **Shader hot-reload:** a purpose-built watcher (poll mtimes, or inotify) on the shader dir reloads
  shaders live on change. High DX value, cheap; kept in core.

### Layer 6 — 2D overlay
- `SpriteBatch` (batched textured quads, one draw per texture/atlas), `stb_truetype` **text**, drawn in an
  **orthographic pass composited over the 3D frame**. Reused for HUD/FPS/debug readouts.

### Layer 7 — Editor
- `Editor`: an in-engine, dockable editor built on **ImGui docking** + **ImGuizmo** — a **viewport panel**
  showing the scene rendered into an **offscreen render target** (the RHI's first render-to-texture use), a
  **hierarchy** tree and **inspector** driving the scene graph, CPU **ray-vs-bounds picking**, and transform
  **gizmos**. Strictly GL-free: it drives the GPU only through RHI handles + a `nativeTextureId` escape hatch,
  so the quarantine holds. Optional tooling — the runtime does not depend on it.

### Layer 8 — Application
- `Engine`: **owns all subsystems**, initializes them in dependency order, runs the main loop
  (`poll input → update(dt) → render → present`), tears down in reverse. Subsystems receive what they
  need explicitly (a context/refs) — no global access.
- `LayerStack`: ordered layers (game layer, 2D overlay layer, debug-UI layer), each getting update/render/
  event hooks — the clean extension point for features and user code.
- **Dear ImGui** as the debug-UI layer (stats, live tweak, scene inspector).

---

## Core feature list (v1 milestone set)

1. Window + GL context + input + fixed/variable-timestep engine loop.
2. Math library (vec/mat/quat/transform), glm-swappable.
3. Generational handle/slot-map used for all resources.
4. RHI abstraction + OpenGL 4.5 Core/DSA backend (buffers, textures, shaders, pipelines, render targets,
   debug callback) — the "only GL lives here" boundary.
5. Forward renderer + camera (perspective/ortho).
6. Mesh + material system + basic lighting (Blinn-Phong: directional + point, via UBOs).
7. Texture / shader / glTF-model loading, **async decode + main-thread upload queue**.
8. Scene graph + Transform hierarchy with world-matrix caching.
9. ResourceManager: cache/dedup + **live shader hot-reload**.
10. 2D overlay: SpriteBatch + text over the 3D scene (HUD). Debug UI (ImGui) + logging + frame stats.

---

## Options to pursue further (staged tracks, pick per interest)

- **Rendering quality:** shadow mapping (directional → point → cascaded) · PBR materials + IBL ·
  deferred/G-buffer renderer · SSAO · post-process stack (bloom, tonemap, FXAA/TAA) · MSAA.
- **Performance:** frustum & occlusion culling · GPU instancing · compute-shader effects · GPU timer
  queries/profiler · a **general job system** · render/frame graph · spatial partitioning (BVH/octree).
- **Animation & sim:** skeletal animation & skinning · particle systems · physics (Bullet/Jolt).
- **Architecture:** ECS (entt or hand-rolled) as an alternative to the scene graph · scene serialization
  (glTF scene / JSON) · **second RHI backend (Vulkan)** — where the RHI abstraction earns its keep ·
  **runtime plugin/`.so` loading** for backends/loaders/game modules.
- **Tooling:** in-engine editor (ImGui docking + transform gizmos) · asset pipeline/cooker · SDF fonts &
  a real UI system.
- **Beyond graphics:** audio · scripting (Lua/sol2) · networking.

---

## Proposed directory structure (standalone repo root)

Fresh `git init` in the new workspace. Per-module `include/`–`src/` split; CMake enforces layering.

```
~/projects/lumina/
  lumina.code-workspace          # VSCode workspace file (open this)
  README.md
  docs/architecture.md           # this plan, living with the project
  CMakeLists.txt                 # CMake + FetchContent for deps (see Build)
  third_party/                   # fetched: glfw, glad, stb, tinygltf, imgui, (glm)
  engine/
    core/      { include/ src/ }  # math, log, assert, Handle<T>/slot-map, events, clock
    platform/  { include/ src/ }  # IWindow+GLFW, input, filesystem
    rhi/
      include/                    # IDevice, IBuffer, ITexture, IPipeline, ... (NO gl headers)
      backends/gl/ { include/ src/ }  # GLDevice etc. — ONLY place including GL
    renderer/  { include/ src/ }  # ForwardRenderer, Camera, Material, Mesh, RenderQueue
    scene/     { include/ src/ }  # Node, Transform, Camera/Light/Mesh nodes
    assets/    { include/ src/ }  # ResourceManager, loaders, upload queue, hot-reload
    overlay2d/ { include/ src/ }  # SpriteBatch, Text
    editor/    { include/ src/ }  # Editor: dockspace, viewport RT, gizmos, picking
    app/       { include/ src/ }  # Engine, LayerStack
  sandbox/                        # runnable demos = the milestones below
  tests/                          # unit tests (doctest or Catch2)
```

## Dependencies (minimal "buy" list, consistent with learning-depth)

- **GLFW** — window/context/input.  **glad** — GL 4.5 function loader.
- **stb_image**, **stb_truetype** — single-header image & font decode.
- **tinygltf** (or **cgltf**) — glTF model import (modern, lean; avoids full assimp).
- **Dear ImGui** — debug UI/tools.  **glm** — *optional*, only if you skip the hand-rolled math.
- **doctest** or **Catch2** — unit tests.

## Build

**CMake + FetchContent** (or vcpkg). A multi-dependency graphics project is CMake's sweet spot, and
per-module targets *enforce the layering*: e.g. the `renderer` target links the `rhi` interface target
but **not** `rhi_gl`, so a stray GL include won't compile. Keep a debug/release split.

---

## Design principles (the "why it stays maintainable" contract)

- **Depend on interfaces, not concretes** (RHI, IWindow) — dependency inversion at the seams.
- **GL is quarantined** in `rhi/backends/gl/` — enforced by CI grep + CMake target isolation.
- **Generational handles over raw GPU pointers** — safe lifetime, dedup, hot-swap, use-after-free detection.
- **Explicit ownership, no singletons** — `Engine` owns subsystems and injects them; global state is banned.
- **Data-oriented hot paths** — contiguous vertex/mesh/instance data; the scene graph is for structure,
  not per-vertex work.
- **Header/impl split per module**, LLVM style / 4-space indent (`.clang-format` in the new repo).
- **Thin abstractions first** — grow the RHI only when a real second backend/threading need appears.

---

## Verification — milestones (each is an independently runnable `sandbox/` demo)

The engine is proven incrementally; every milestone is a demoable portfolio artifact.

- **M0 — Bootstrap:** window opens, RHI clears to a color, ImGui overlay draws. *Proves* platform + RHI init.
- **M1 — Hello Triangle:** triangle via RHI (shader + vertex buffer + pipeline). *Proves* the RHI resource/draw path with zero GL calls outside the backend.
- **M2 — Spinning textured cube:** camera + transform + texture + UBO. *Proves* math, camera, textures, uniforms.
- **M3 — Lit glTF model:** async-loaded model, Blinn-Phong directional + point light, material system. *Proves* async loaders, materials, lighting.
- **M4 — Scene + hot-reload:** multi-node scene graph; edit a shader file and see it reload live. *Proves* scene graph + resource hot-reload.
- **M5 — 2D HUD:** FPS text + a sprite in the ortho overlay pass over the 3D scene. *Proves* the 2D overlay + compositing.
- **M6 — Editor foundation:** a dockable editor with the scene rendered into a viewport render target, a hierarchy/inspector, click-picking and transform gizmos. *Proves* offscreen render targets (RHI) + tooling that stays entirely above the RHI. First milestone of the post-v1 platform track.
- **M7 — Data-driven materials + shader editor:** a material is {a shader} + {named parameter values}; the built-in and authored shaders expose their params as LOOSE uniforms, discovered by reflection, so the inspector auto-generates a widget per param and the Shader panel edits GLSL live (last-good kept on error). *Proves* shader reflection (RHI) + a data-driven material system. Visuals now arrive as authored content rather than renderer rewrites.

Run each demo, confirm the visual/behavioral result, and add a unit test per module (math ops, transform
composition, handle/generation lifetime, resource-cache dedup) with doctest/Catch2.

---

## Open decisions (defaults chosen — change any at approval)

1. **Math:** hand-rolled (recommended, high learning value) vs. glm. *Default: hand-rolled, glm-compatible API.*
2. **Model import:** tinygltf/glTF-only (recommended, lean) vs. assimp (many formats, heavier). *Default: tinygltf.*
3. **Test framework:** doctest (recommended, tiny/fast) vs. Catch2. *Default: doctest.*
4. **Repo/workspace name & location** — resolved: **lumina** at **`~/projects/lumina`**.
