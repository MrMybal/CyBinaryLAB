cmake_minimum_required(VERSION 3.21)
project(CyBinaryLab VERSION 0.5.3 LANGUAGES C CXX)

include(GNUInstallDirs)
include(GenerateExportHeader)
include(CMakePackageConfigHelpers)

option(CYBINARYLAB_BUILD_TESTS "Build CyBinaryLab tests" ${PROJECT_IS_TOP_LEVEL})
option(CYBINARYLAB_BUILD_APP "Build the standalone CyBinaryLab application" OFF)
option(CYBINARYLAB_BUILD_MCP "Build the stdio agent server without the desktop app" OFF)
option(CYBINARYLAB_BUILD_AGENT "Build the portable agent integration without the desktop app" OFF)
option(CYBINARYLAB_WITH_CODE_MODE "Enable the optional embedded CyMCPSDK Code Mode" ON)
option(CYBINARYLAB_WITH_QPDF "Enable PDF attachment analysis with qpdf" OFF)
option(CYBINARYLAB_WITH_JPEG "Enable JPEG coefficient analysis with libjpeg" OFF)
option(CYBINARYLAB_WITH_LIEF "Enable PE, ELF and Mach-O inspection with LIEF" OFF)
option(CYBINARYLAB_WITH_CAPSTONE "Enable executable section disassembly with Capstone" OFF)

add_library(CyBinaryLab
    src/source.cpp
    src/formats.cpp
    src/zip.cpp
    src/fragments.cpp
    src/scan.cpp
    src/hex.cpp
    src/binary_diff.cpp
    src/annotations.cpp
    src/executable.cpp
    src/disassembly.cpp
    src/steganalysis.cpp
    src/models.cpp
    src/pdf.cpp
    src/jpeg.cpp
    src/process.cpp
    src/pronom.cpp
    src/hashes.cpp
    src/volumes.cpp
    src/rules.cpp
    src/assessment.cpp
    third_party/miniz/miniz_tinfl.c
    third_party/pugixml/pugixml.cpp
)
add_library(CyBinaryLab::CyBinaryLab ALIAS CyBinaryLab)

generate_export_header(CyBinaryLab
    BASE_NAME CYBINARYLAB
    EXPORT_FILE_NAME "${CMAKE_CURRENT_BINARY_DIR}/include/cybinarylab/export.hpp"
)
set_target_properties(CyBinaryLab PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS OFF
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES
    VERSION "${PROJECT_VERSION}"
    SOVERSION "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}"
)
target_compile_features(CyBinaryLab PUBLIC cxx_std_20 PRIVATE c_std_99)
if(ANDROID)
    # NDK 27's libc++ still gates the C++20 stop-token headers. Check that the
    # implementation links before propagating its required opt-in to consumers.
    include(CheckCXXSourceCompiles)
    include(CMakePushCheckState)
    cmake_push_check_state()
    string(APPEND CMAKE_REQUIRED_FLAGS " -std=c++20")
    set(cybinarylab_stop_probe "#include <stop_token>\nint main() { std::stop_source source; source.request_stop(); return !source.get_token().stop_requested(); }")
    check_cxx_source_compiles("${cybinarylab_stop_probe}" CYBINARYLAB_HAS_STOP_TOKEN)
    if(NOT CYBINARYLAB_HAS_STOP_TOKEN)
        cmake_push_check_state()
        set(CMAKE_REQUIRED_DEFINITIONS -D_LIBCPP_ENABLE_EXPERIMENTAL)
        check_cxx_source_compiles("${cybinarylab_stop_probe}" CYBINARYLAB_HAS_EXPERIMENTAL_STOP_TOKEN)
        cmake_pop_check_state()
        if(NOT CYBINARYLAB_HAS_EXPERIMENTAL_STOP_TOKEN)
            message(FATAL_ERROR "This Android libc++ lacks C++20 stop_token; use a compatible NDK")
        endif()
        target_compile_definitions(CyBinaryLab PUBLIC _LIBCPP_ENABLE_EXPERIMENTAL)
    endif()
    cmake_pop_check_state()
endif()
target_include_directories(CyBinaryLab PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)
target_include_directories(CyBinaryLab SYSTEM PRIVATE
    third_party/miniz third_party/picosha2 third_party/pugixml src/miniz
)
set_source_files_properties(src/pronom.cpp third_party/pugixml/pugixml.cpp
    PROPERTIES COMPILE_DEFINITIONS "pugi=cybinarylab_pugi")
target_compile_definitions(CyBinaryLab PRIVATE
    MINIZ_NO_ARCHIVE_APIS MINIZ_NO_DEFLATE_APIS MINIZ_NO_STDIO MINIZ_NO_ZLIB_COMPATIBLE_NAMES
)
if(MSVC)
    target_compile_options(CyBinaryLab PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/W4>")
else()
    target_compile_options(CyBinaryLab PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>")
endif()
get_target_property(cybinarylab_type CyBinaryLab TYPE)
if(cybinarylab_type STREQUAL "STATIC_LIBRARY")
    target_compile_definitions(CyBinaryLab PUBLIC CYBINARYLAB_STATIC_DEFINE)
endif()

set(CYBINARYLAB_PACKAGE_NEEDS_QPDF OFF)
set(CYBINARYLAB_PACKAGE_NEEDS_JPEG OFF)
set(CYBINARYLAB_PACKAGE_LIEF_COMPONENT "")
set(CYBINARYLAB_PACKAGE_NEEDS_CAPSTONE OFF)
if(CYBINARYLAB_WITH_QPDF)
    find_package(qpdf 12 CONFIG REQUIRED)
    target_compile_definitions(CyBinaryLab PRIVATE CYBINARYLAB_HAS_QPDF)
    target_link_libraries(CyBinaryLab PRIVATE qpdf::libqpdf)
    if(cybinarylab_type STREQUAL "STATIC_LIBRARY")
        set(CYBINARYLAB_PACKAGE_NEEDS_QPDF ON)
    endif()
endif()

if(CYBINARYLAB_WITH_JPEG)
    find_package(JPEG REQUIRED)
    target_sources(CyBinaryLab PRIVATE src/jpeg_backend.c)
    target_compile_definitions(CyBinaryLab PRIVATE CYBINARYLAB_HAS_JPEG)
    target_link_libraries(CyBinaryLab PRIVATE JPEG::JPEG)
    if(cybinarylab_type STREQUAL "STATIC_LIBRARY")
        set(CYBINARYLAB_PACKAGE_NEEDS_JPEG ON)
    endif()
endif()
if(CYBINARYLAB_WITH_LIEF)
    find_package(LIEF 1.0...<2 CONFIG REQUIRED)
    target_compile_definitions(CyBinaryLab PRIVATE CYBINARYLAB_HAS_LIEF)
    target_link_libraries(CyBinaryLab PRIVATE LIEF::LIEF)
    if(cybinarylab_type STREQUAL "STATIC_LIBRARY")
        get_target_property(cybinarylab_lief_type LIEF::LIEF TYPE)
        if(cybinarylab_lief_type STREQUAL "STATIC_LIBRARY")
            set(CYBINARYLAB_PACKAGE_LIEF_COMPONENT STATIC)
        else()
            set(CYBINARYLAB_PACKAGE_LIEF_COMPONENT SHARED)
        endif()
    endif()
endif()

if(CYBINARYLAB_WITH_CAPSTONE)
    find_package(capstone 5.0.7...<6 CONFIG REQUIRED)
    if(TARGET capstone::capstone_static AND
        (cybinarylab_type STREQUAL "STATIC_LIBRARY" OR NOT TARGET capstone::capstone_shared))
        set(cybinarylab_capstone_target capstone::capstone_static)
    elseif(TARGET capstone::capstone_shared)
        set(cybinarylab_capstone_target capstone::capstone_shared)
    elseif(TARGET capstone::capstone)
        set(cybinarylab_capstone_target capstone::capstone)
    else()
        message(FATAL_ERROR "The Capstone package does not export a supported library target")
    endif()
    target_compile_definitions(CyBinaryLab PRIVATE CYBINARYLAB_HAS_CAPSTONE)
    target_link_libraries(CyBinaryLab PRIVATE ${cybinarylab_capstone_target})
    if(cybinarylab_type STREQUAL "STATIC_LIBRARY")
        set(CYBINARYLAB_PACKAGE_NEEDS_CAPSTONE ON)
    endif()
endif()

set(cybinarylab_package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/CyBinaryLab")
configure_package_config_file(cmake/CyBinaryLabConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/CyBinaryLabConfig.cmake"
    INSTALL_DESTINATION "${cybinarylab_package_dir}"
    PATH_VARS CMAKE_INSTALL_DATADIR
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/CyBinaryLabConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMinorVersion
)
install(TARGETS CyBinaryLab EXPORT CyBinaryLabTargets)
install(DIRECTORY include/cybinarylab DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/include/cybinarylab/export.hpp"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/cybinarylab")
install(EXPORT CyBinaryLabTargets NAMESPACE CyBinaryLab:: DESTINATION "${cybinarylab_package_dir}")
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/CyBinaryLabConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/CyBinaryLabConfigVersion.cmake"
    DESTINATION "${cybinarylab_package_dir}")
install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/CyBinaryLab")
install(FILES third_party/miniz/LICENSE
    DESTINATION "${CMAKE_INSTALL_DATADIR}/CyBinaryLab" RENAME LICENSE-miniz)
install(FILES third_party/picosha2/LICENSE
    DESTINATION "${CMAKE_INSTALL_DATADIR}/CyBinaryLab" RENAME LICENSE-PicoSHA2)
install(FILES third_party/pugixml/LICENSE.md
    DESTINATION "${CMAKE_INSTALL_DATADIR}/CyBinaryLab" RENAME LICENSE-pugixml)
if(CYBINARYLAB_WITH_LIEF)
    install(FILES third_party/lief/LICENSE.txt DESTINATION "${CMAKE_INSTALL_DATADIR}/CyBinaryLab/lief")
endif()
if(CYBINARYLAB_WITH_CAPSTONE)
    install(FILES third_party/capstone/LICENSE.TXT third_party/capstone/LICENSE_LLVM.TXT
        DESTINATION "${CMAKE_INSTALL_DATADIR}/CyBinaryLab/capstone")
endif()
install(DIRECTORY data/pronom DESTINATION "${CMAKE_INSTALL_DATADIR}/CyBinaryLab")

if(CYBINARYLAB_BUILD_TESTS)
    enable_testing()
    add_executable(CyBinaryLabTests tests/tests.cpp)
    target_link_libraries(CyBinaryLabTests PRIVATE CyBinaryLab::CyBinaryLab)
    add_test(NAME CyBinaryLabTests COMMAND CyBinaryLabTests "${CMAKE_CURRENT_SOURCE_DIR}/data/pronom")
    add_executable(CyBinaryLabHexTests tests/hex_tests.cpp)
    target_link_libraries(CyBinaryLabHexTests PRIVATE CyBinaryLab::CyBinaryLab)
    add_test(NAME CyBinaryLabHexTests COMMAND CyBinaryLabHexTests)
    add_executable(CyBinaryLabForensicsTests tests/forensics_tests.cpp)
    target_link_libraries(CyBinaryLabForensicsTests PRIVATE CyBinaryLab::CyBinaryLab)
    add_test(NAME CyBinaryLabForensicsTests COMMAND CyBinaryLabForensicsTests)
    add_executable(CyBinaryLabExecutableTests tests/executable_tests.cpp)
    target_link_libraries(CyBinaryLabExecutableTests PRIVATE CyBinaryLab::CyBinaryLab)
    add_test(NAME CyBinaryLabExecutableTests COMMAND CyBinaryLabExecutableTests
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/executable")
    add_executable(CyBinaryLabDisassemblyTests tests/disassembly_tests.cpp)
    target_link_libraries(CyBinaryLabDisassemblyTests PRIVATE CyBinaryLab::CyBinaryLab)
    add_test(NAME CyBinaryLabDisassemblyTests COMMAND CyBinaryLabDisassemblyTests
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/executable")
    set(CYBINARYLAB_TEST_DROID_JAVA "" CACHE FILEPATH "Absolute Java executable for the optional DROID integration test")
    set(CYBINARYLAB_TEST_DROID_JAR "" CACHE FILEPATH "DROID command-line JAR for the optional integration test")
    if(CYBINARYLAB_TEST_DROID_JAVA AND CYBINARYLAB_TEST_DROID_JAR)
        add_test(NAME CyBinaryLabDroid COMMAND CyBinaryLabTests --droid "${CMAKE_CURRENT_SOURCE_DIR}/data/pronom"
            "${CYBINARYLAB_TEST_DROID_JAVA}" "${CYBINARYLAB_TEST_DROID_JAR}")
        set_tests_properties(CyBinaryLabDroid PROPERTIES TIMEOUT 240)
    endif()
endif()

option(CYBINARYLAB_BUILD_FUZZERS "Build the parser fuzzing targets (see tests/fuzz/README.md)" OFF)
if(CYBINARYLAB_BUILD_FUZZERS)
    add_subdirectory(tests/fuzz)
endif()

if(CYBINARYLAB_BUILD_APP OR CYBINARYLAB_BUILD_MCP OR CYBINARYLAB_BUILD_AGENT)
    add_subdirectory(agent)
endif()
if(CYBINARYLAB_BUILD_APP OR CYBINARYLAB_BUILD_MCP)
    add_subdirectory(app)
endif()
