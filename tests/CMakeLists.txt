cmake_minimum_required(VERSION 3.21)

add_executable(tst_core tst_core.cpp)
target_link_libraries(tst_core PRIVATE veyra_core Qt6::Test ZLIB::ZLIB)

# The translation test needs the compiled translation file.
if(TARGET Veyra_lrelease)
    add_dependencies(tst_core Veyra_lrelease)
endif()
target_compile_definitions(tst_core PRIVATE VEYRA_BUILD_DIR="${CMAKE_BINARY_DIR}")
add_test(NAME tst_core COMMAND tst_core)
set_tests_properties(tst_core PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
