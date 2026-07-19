---
name: new-module
description: Scaffold a new Lumina engine module (or sandbox demo) with the standard include/src layout, a CMake target, and correct layering. Use when adding a new engine layer/subsystem or a new milestone demo.
---

# Scaffold a new Lumina module

Create a new engine module consistent with the project's layering and conventions
(see `CLAUDE.md` and `docs/architecture.md`).

## Steps

1. **Confirm the module name and layer.** Engine modules live under `engine/<name>/` and belong to one
   layer in the bottom-up order `core → platform → rhi → renderer → scene → assets → overlay2d → app`.
   A module may depend **only** on modules from lower layers.

2. **Create the layout:**
   ```
   engine/<name>/
     include/lumina/<name>/   # public headers (namespaced path)
     src/                     # implementation
     CMakeLists.txt
   ```

3. **Write `engine/<name>/CMakeLists.txt`** as a library target named `lumina_<name>`:
   ```cmake
   add_library(lumina_<name>
       src/<file>.cpp
   )
   target_include_directories(lumina_<name> PUBLIC include)
   target_link_libraries(lumina_<name> PUBLIC
       lumina_<lower_layer_dep>   # only lower-layer modules
   )
   ```
   For the GL backend only, link the GL deps here — **never** from a higher layer.

4. **Wire it up:** uncomment / add `add_subdirectory(<name>)` in `engine/CMakeLists.txt`.

5. **Respect the invariants:** no `gl*` includes outside `engine/rhi/backends/gl/`; no singletons;
   resources referenced by generational handles from `core`.

6. **Add a test target** in `tests/` (`lumina_<name>_tests` linking `doctest`) when the module has
   testable logic.

## Sandbox demos

For a milestone demo instead, create `sandbox/<mN_name>/` with a `CMakeLists.txt` defining an executable
that links the engine libraries it needs, and add `add_subdirectory(<mN_name>)` to `sandbox/CMakeLists.txt`.
