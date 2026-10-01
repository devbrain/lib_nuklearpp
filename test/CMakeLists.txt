# =============================================================================
# nuklearpp Tests
# =============================================================================

# Fetch doctest via neutrino-cmake
include(${NEUTRINO_CMAKE_DIR}/deps/doctest.cmake)
neutrino_fetch_doctest()

add_executable(nuklearpp_unittest
    main.cc
    test_scaffolding.cc
)

target_link_libraries(nuklearpp_unittest
    PRIVATE
        nuklearpp
        doctest::doctest
)

neutrino_target_warnings(nuklearpp_unittest)

set_target_properties(nuklearpp_unittest PROPERTIES
    FOLDER "Tests"
)

include(CTest)
add_test(NAME nuklearpp_unittest COMMAND nuklearpp_unittest)
