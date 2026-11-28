cmake_minimum_required(VERSION 3.21)
project(CyBinaryLabUI VERSION 0.1.0 LANGUAGES CXX)

if(NOT TARGET CyBinaryLab::CyBinaryLab)
    find_package(CyBinaryLab 0.5 CONFIG REQUIRED)
endif()

set(CYBINARYLAB_UI_CYUI_SOURCE_DIR "" CACHE PATH "Path to CyUI when CyUI::Core is not provided by the host")
if(NOT TARGET CyUI::Core)
    if(NOT CYBINARYLAB_UI_CYUI_SOURCE_DIR OR NOT EXISTS "${CYBINARYLAB_UI_CYUI_SOURCE_DIR}/include/cyui/Core.h")
        message(FATAL_ERROR "Provide CyUI::Core or set CYBINARYLAB_UI_CYUI_SOURCE_DIR to a CyUI checkout")
    endif()
    function(cybinarylab_ui_add_cyui)
        set(CYUI_BUILD_DEMO OFF)
        set(CYUI_BUILD_MARKDOWN_DEMO OFF)
        set(CYUI_BUILD_PORTABLE_DEMO OFF)
        set(CYUI_BUILD_AUDIO OFF)
        set(CYUI_BUILD_GALLERY OFF)
        set(CYUI_BUILD_TESTS OFF)
        set(CYUI_BUILD_WEB_CEF OFF)
        set(CYUI_MODULES HexView)
        add_subdirectory("${CYBINARYLAB_UI_CYUI_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/cyui" EXCLUDE_FROM_ALL)
    endfunction()
    cybinarylab_ui_add_cyui()
endif()
if(NOT TARGET CyUI::HexView)
    message(FATAL_ERROR "Enable HexView in the host's CYUI_MODULES with CyUI 1.3.0 or later")
endif()

add_library(CyBinaryLabUI STATIC
    src/hex_view.cpp
    src/inspector.cpp
    src/localization.cpp
    src/pages.cpp
    src/pages_advanced.cpp
    src/pages_case.cpp
    src/results_views.cpp
    src/workspace.cpp)
add_library(CyBinaryLab::UI ALIAS CyBinaryLabUI)
target_include_directories(CyBinaryLabUI PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(CyBinaryLabUI PUBLIC cxx_std_20)
target_link_libraries(CyBinaryLabUI PUBLIC CyBinaryLab::CyBinaryLab CyUI::HexView)
set_target_properties(CyBinaryLabUI PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(CyBinaryLabUI PRIVATE /W4 /utf-8)
else()
    target_compile_options(CyBinaryLabUI PRIVATE -Wall -Wextra -Wpedantic)
endif()

option(CYBINARYLAB_UI_BUILD_TESTS "Build the headless UI integration test" OFF)
if(CYBINARYLAB_UI_BUILD_TESTS)
    enable_testing()
    add_executable(CyBinaryLabUISmoke tests/smoke.cpp)
    target_link_libraries(CyBinaryLabUISmoke PRIVATE CyBinaryLab::UI)
    if(MSVC)
        target_compile_options(CyBinaryLabUISmoke PRIVATE /utf-8)
    endif()
    add_test(NAME CyBinaryLabUISmoke COMMAND CyBinaryLabUISmoke)
endif()
