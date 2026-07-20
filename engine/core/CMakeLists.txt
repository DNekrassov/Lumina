# Layer 0 — Core: math (later), logging, asserts, Handle<T>/slot-map, events.
# Depends on nothing else in the engine. Header-only pieces (handle, slot_map)
# plus a small compiled sink for logging.
add_library(lumina_core
    src/log.cpp
    src/load_worker.cpp
    src/file_watcher.cpp
)

target_include_directories(lumina_core PUBLIC include)

# C++20 across the engine (std::format is used here).
target_compile_features(lumina_core PUBLIC cxx_std_20)

# The load worker runs on a std::thread.
find_package(Threads REQUIRED)
target_link_libraries(lumina_core PUBLIC Threads::Threads)
