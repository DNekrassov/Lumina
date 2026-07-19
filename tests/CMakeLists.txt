# Unit tests (doctest by default; see docs/architecture.md open decisions).
# One test target per engine module, added as modules gain content, e.g.:
#
#   add_executable(core_tests core_tests.cpp)
#   target_link_libraries(core_tests PRIVATE lumina_core doctest::doctest)
#   add_test(NAME core_tests COMMAND core_tests)
