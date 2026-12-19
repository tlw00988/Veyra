cmake_minimum_required(VERSION 3.21)

add_executable(tst_core tst_core.cpp)
target_link_libraries(tst_core PRIVATE veyra_core Qt6::Test ZLIB::ZLIB)

if(WIN32)
    get_filename_component(VEYRA_QT_INSTALL_PREFIX "${Qt6Core_DIR}/../../.." ABSOLUTE)
    set(VEYRA_TEST_ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${VEYRA_QT_INSTALL_PREFIX}/plugins/platforms")
else()
    set(VEYRA_TEST_ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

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
set_tests_properties(tst_core PROPERTIES ENVIRONMENT "${VEYRA_TEST_ENVIRONMENT}")

add_executable(tst_theme
    tst_theme.cpp
    ../src/ui/Theme.cpp
    ../src/ui/Theme.h
)
target_include_directories(tst_theme PRIVATE ../src)
target_link_libraries(tst_theme PRIVATE Qt6::Widgets Qt6::Test)
add_test(NAME tst_theme COMMAND tst_theme)
set_tests_properties(tst_theme PROPERTIES ENVIRONMENT "${VEYRA_TEST_ENVIRONMENT}")

if(WIN32)
    if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.22")
        set_tests_properties(tst_core tst_theme PROPERTIES
            ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:${VEYRA_QT_INSTALL_PREFIX}/bin")
    else()
        foreach(test_target tst_core tst_theme)
            add_custom_command(TARGET ${test_target} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_RUNTIME_DLLS:${test_target}>
                    $<TARGET_FILE_DIR:${test_target}>
                COMMAND_EXPAND_LISTS
            )
        endforeach()
    endif()
endif()
