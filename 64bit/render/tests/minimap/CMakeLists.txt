# c5r::minimap tests (epic 0377, ticket 5202; minimap-server.md section 3).
# c5r_minimap_test: the synthetic unit tests (ctest). Its game-texture case reads C5R_GAME_DIR as the other render tests.
# c5r_minimap_compare: the comparison against step A's texture (the EXE's own picture) of the recorded states that
# mkstate.py writes into scratch. Built, NOT registered with ctest (the states exist only where the recordings are):
#   c5r_minimap_compare <state folder>   (or C5R_MINIMAP_STATES); one SKIP line and exit 77 when the folder is absent.
c5r_add_test(c5r_minimap_test minimap_test.cpp)
# c5r_minimap_coast_test: the coast and the outer fog hexes against recorded pixels (ticket 5946; section 8). No game files.
c5r_add_test(c5r_minimap_coast_test coast_test.cpp)
add_executable(c5r_minimap_compare compare.cpp)
target_link_libraries(c5r_minimap_compare PRIVATE c5render)
target_compile_options(c5r_minimap_compare PRIVATE ${C5R_WARN})
