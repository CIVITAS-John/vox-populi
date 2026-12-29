# c5r::ice tests of ticket 5675 (fork #100: the camera test of the ice's chunks). Every *_test.cpp here is its own test
# executable c5r_ice_<name>. The seam G ice helpers (../seamg/ice_util.cpp: device, target, the shared inputs t7-t10 of
# task 4301's reference set) and the shaders tests' builders (../shaders/testutil.cpp) are linked in, read only. Inputs as
# the seam G ice tests: C5R_ICE_HUGE (4307's huge set), C5R_ICE_REF (4301's set), C5R_EXE, C5R_GAME_DIR; a missing
# reference set FAILS, a missing EXE or install skips (render/build.py --test counts a skip as a failure).
file(GLOB _ice_tests RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp)
foreach(t ${_ice_tests})
    string(REPLACE "_test.cpp" "" _n ${t})
    c5r_add_test(c5r_ice_${_n} ${t} ${CMAKE_CURRENT_SOURCE_DIR}/../seamg/ice_util.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../shaders/testutil.cpp)
    target_include_directories(c5r_ice_${_n} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../shaders ${CMAKE_CURRENT_SOURCE_DIR}/../seamg)
endforeach()
