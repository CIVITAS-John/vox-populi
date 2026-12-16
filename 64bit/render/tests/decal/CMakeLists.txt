# c5r::decal::DecalPass tests (issue 4104, epic 0166). The reference tests need C5R_EXE (the EXE's shaders) and the four
# reference tiles made by mkref_decal.py from 4109's set (C5R_DECAL_REF, default the kept folder
# C:/c5-64bit-work/keep/4104-decal-ref/ref, originals F:/c5-64bit-work/0166/4104/ref, ticket 5392; game data, never
# committed); the install arm reads C5R_DECAL_GAME_DIR / C5R_DECAL_MODS (default the kept folder
# F:/c5-64bit-work/keep/5401-test-inputs/decal-install, a copy of F:/c5-instances/c5h-g's, ticket 5401). A missing input fails the test by name.
# Ticket 5392: the test's own watchdog (C5R_DECAL_WATCHDOG_S, default 300 s) fails a run that crawls (a saturated input
# drive) with one loud line; ctest's TIMEOUT 600 is the backstop. The usual run takes about 11 s.
c5r_add_test(c5r_decal_test decal_test.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../shaders/testutil.cpp)
target_include_directories(c5r_decal_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../shaders)
set_tests_properties(c5r_decal_test PROPERTIES TIMEOUT 600)
