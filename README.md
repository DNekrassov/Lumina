# Lumina

A modular OpenGL graphics engine in C++, built for learning depth: a 3D scene core with a 2D overlay,
where OpenGL lives behind a Render Hardware Interface (RHI) so the rest of the engine never touches
`gl*` directly. See [docs/architecture.md](docs/architecture.md) for the full architecture and roadmap.

## Status

Bootstrap — workspace scaffolding only. No engine subsystems implemented yet.

## Layout

```
engine/      # bottom-up layers: core -> platform -> rhi -> renderer -> scene -> assets -> overlay2d -> app
  rhi/backends/gl/   # the ONLY place allowed to #include an OpenGL header
sandbox/     # runnable milestone demos (M0..M5)
tests/       # unit tests
third_party/ # dependencies (fetched via CMake FetchContent)
docs/        # architecture & roadmap
```

## Build (placeholder)

```sh
cmake -S . -B build
cmake --build build
```

Requires CMake ≥ 3.20 and a C++20 compiler. Dependencies (GLFW, glad, stb, tinygltf, Dear ImGui,
doctest) are pulled via CMake `FetchContent` as modules come online.
