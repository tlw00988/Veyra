cmake_minimum_required(VERSION 3.21)

add_executable(tst_core tst_core.cpp)
target_link_libraries(tst_core PRIVATE veyra_core Qt6::Test ZLIB::ZLIB)

# The icon fallback test needs the embedded icons with the same resource
# layout the launcher uses (:/icons/breeze/<name>.svg through
# QIcon::setFallbackSearchPaths; the launcher embeds all of data/icons).
qt_add_resources(tst_core "testicons"
    PREFIX "/"
    BASE "../data"
    FILES
        ../data/icons/breeze/view-download.svg
        ../data/icons/breeze/application-x-executable.svg
)

# The translation test needs the compiled translation file.
if(TARGET Veyra_lrelease)
    add_dependencies(tst_core Veyra_lrelease)
endif()
target_compile_definitions(tst_core PRIVATE VEYRA_BUILD_DIR="${CMAKE_BINARY_DIR}")
add_test(NAME tst_core COMMAND tst_core)
set_tests_properties(tst_core PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
