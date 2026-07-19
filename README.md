# Lumina

A modular OpenGL graphics engine in C++, built for learning depth: a 3D scene core with a 2D overlay,
where OpenGL lives behind a Render Hardware Interface (RHI) so the rest of the engine never touches
`gl*` directly. See [docs/architecture.md](docs/architecture.md) for the full architecture and roadmap.

## Status

**M0 — Bootstrap** ✅ — a window opens, the RHI clears the framebuffer to a color, and a Dear ImGui
overlay draws live frame stats. Proves the platform + RHI init path, with the `Engine` owning every
subsystem and no OpenGL header included above the RHI. Next up: **M1 — Hello Triangle**.

## Layout

```
engine/      # bottom-up layers: core -> platform -> rhi -> renderer -> scene -> assets -> overlay2d -> app
  rhi/backends/gl/   # the ONLY place allowed to #include an OpenGL header
sandbox/     # runnable milestone demos (M0..M5)
tests/       # unit tests
third_party/ # dependencies (fetched via CMake FetchContent)
docs/        # architecture & roadmap
```

## Build

```sh
cmake -S . -B build           # configure; fetches deps on first run (needs network)
cmake --build build -j        # build the engine libraries + demos
ctest --test-dir build        # run unit tests (doctest) + the GL-boundary check
```

Requires **CMake ≥ 3.20** and a **C++20 compiler** (developed with GCC 13). Most dependencies —
GLFW, glad, Dear ImGui, doctest — are fetched automatically via CMake `FetchContent`, pinned to
fixed versions in [cmake/deps.cmake](cmake/deps.cmake).

### Linux system packages

GLFW links against the OS windowing system, so its development headers must come from your system
package manager (they can't be vendored). On a Debian/Ubuntu **X11** session:

```sh
sudo apt install libxinerama-dev libxcursor-dev libxi-dev
```

(`libx11-dev` and `libxrandr-dev` are typically already installed.) The build selects GLFW's **X11**
backend by default; on a Wayland session, flip `GLFW_BUILD_WAYLAND`/`GLFW_BUILD_X11` in
`cmake/deps.cmake` and install the Wayland dev packages (`libwayland-dev`, `libxkbcommon-dev`,
`wayland-protocols`) instead.

## Run

Milestone demos are independent executables under `sandbox/`. The M0 bootstrap — window, colored
clear, and an ImGui frame-stats overlay (ESC to close):

```sh
./build/bin/m0_bootstrap
```
