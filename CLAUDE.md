# Lumina — project instructions for Claude

Lumina is a modular **C++ OpenGL graphics engine**, built at learning/portfolio depth: a 3D scene core
with a 2D overlay. Full architecture and roadmap: [docs/architecture.md](docs/architecture.md).

## Non-negotiable invariants

- **RHI boundary:** OpenGL is abstracted behind a Render Hardware Interface. The **only** place allowed
  to `#include` an OpenGL/glad header is `engine/rhi/backends/gl/`. Nothing above the RHI touches `gl*`.
  Enforced by CMake target isolation (a stray GL include won't link) and a CI grep.
- **Strict bottom-up layering** — each layer depends only on the ones below it:
  `core → platform → rhi → renderer → scene → assets → overlay2d → editor → app`.
- **Generational slot-map handles** (`Handle<T> = {index, generation}`) for all GPU/engine resources —
  not refcounted smart pointers.
- **No singletons / no global state.** The `Engine` object owns every subsystem and injects it explicitly.
- **Purpose-built.** Design each subsystem for what this engine needs. Do **not** import or adapt
  Daniel's prior ILRD exercise code as building blocks. Standard third-party libs are fine (see below).

## Scope guardrails (v1)

- Renderer: forward + Blinn-Phong (directional + point lights). PBR, shadows, deferred, post-processing
  are *later options*, not v1.
- No general job system and no dynamic `.so` plugin loader in v1 — both are deferred.

## Dependencies (the "buy" list)

GLFW, glad, stb_image / stb_truetype, tinygltf, Dear ImGui, doctest — pulled via CMake `FetchContent`.
Everything else is hand-rolled (including a glm-compatible math library).

## Build & run

```sh
cmake -S . -B build           # requires CMake >= 3.20, a C++20 compiler
cmake --build build
ctest --test-dir build        # unit tests (doctest)
```

Milestone demos live in `sandbox/` (M0..M5 in the architecture doc); each is an independent executable.

## Conventions

- **Style:** LLVM base, 4-space indent (`.clang-format` at repo root). Header/impl split per module
  (`include/` + `src/`).
- **C++20.**
- Keep the RHI thin — grow it only when a real second backend or threading need appears.
- New engine module? Scaffold it with the `/new-module` skill so the layout and CMake wiring stay consistent.

## Working with Daniel

Systems-level C++ background; wants to understand internals and design trade-offs, not just working code.
Explain the "why", flag alternatives, and don't hand-wave.
