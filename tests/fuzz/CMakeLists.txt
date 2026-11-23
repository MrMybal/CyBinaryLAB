# Fuzz harnesses for the CyBinaryLab engine.
#
# Included from the top-level CMakeLists.txt with:
#   if(CYBINARYLAB_BUILD_FUZZERS)
#       add_subdirectory(tests/fuzz)
#   endif()
#
# CYBINARYLAB_FUZZ_ENGINE selects how the harnesses are built:
#   libfuzzer  Real fuzzing: libFuzzer + AddressSanitizer (MSVC 2022 /fsanitize=fuzzer, or Clang).
#              The CyBinaryLab library target is instrumented too (coverage + ASan), so use a
#              dedicated build directory and a RelWithDebInfo or Release configuration.
#   replay     Plain executables with their own main() that run files or directories given on
#              the command line once through LLVMFuzzerTestOneInput. Works with any compiler.
# In both modes, ctest replays the seed corpus (tests/fixtures/executable, tests/corpus and the
# generated seeds) through every harness.

set(CYBINARYLAB_FUZZ_ENGINE "replay" CACHE STRING "Fuzz harness engine: libfuzzer or replay")
set_property(CACHE CYBINARYLAB_FUZZ_ENGINE PROPERTY STRINGS libfuzzer replay)
option(CYBINARYLAB_FUZZ_SANITIZE_REPLAY "Build replay harnesses (and the library) with AddressSanitizer" OFF)
option(CYBINARYLAB_FUZZ_INSTRUMENT_LIBRARY "Apply the fuzzing/sanitizer flags to the CyBinaryLab library target" ON)
set(CYBINARYLAB_FUZZ_SECONDS "60" CACHE STRING "Duration of each cybinarylab_fuzz_*_run target, in seconds")

if(NOT CYBINARYLAB_FUZZ_ENGINE MATCHES "^(libfuzzer|replay)$")
    message(FATAL_ERROR "CYBINARYLAB_FUZZ_ENGINE must be 'libfuzzer' or 'replay', not '${CYBINARYLAB_FUZZ_ENGINE}'")
endif()
if(NOT TARGET CyBinaryLab::CyBinaryLab)
    message(FATAL_ERROR "tests/fuzz requires the CyBinaryLab::CyBinaryLab target")
endif()

get_filename_component(cybinarylab_fuzz_repo "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(cybinarylab_fuzz_seed_dir "${CMAKE_CURRENT_BINARY_DIR}/seeds/generated")
set(cybinarylab_fuzz_seed_dirs
    "${cybinarylab_fuzz_repo}/tests/fixtures/executable"
    "${cybinarylab_fuzz_repo}/tests/corpus"
    "${cybinarylab_fuzz_seed_dir}")
set(cybinarylab_fuzz_dict "${CMAKE_CURRENT_LIST_DIR}/cybinarylab.dict")

# ------------------------------------------------------------------------- compiler flags
set(cybinarylab_fuzz_compile "")
set(cybinarylab_fuzz_link "")
set(cybinarylab_fuzz_library_compile "")
set(cybinarylab_fuzz_uses_asan OFF)
set(cybinarylab_fuzz_msvc OFF)
if(MSVC AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(cybinarylab_fuzz_msvc ON)
endif()

if(CYBINARYLAB_FUZZ_ENGINE STREQUAL "libfuzzer")
    set(cybinarylab_fuzz_uses_asan ON)
    if(cybinarylab_fuzz_msvc)
        if(MSVC_VERSION LESS 1930)
            message(FATAL_ERROR "libFuzzer with MSVC requires Visual Studio 2022 (MSVC 19.30 or newer)")
        endif()
        set(cybinarylab_fuzz_compile /fsanitize=address /fsanitize=fuzzer /Zi)
        set(cybinarylab_fuzz_link /INCREMENTAL:NO /DEBUG)
        set(cybinarylab_fuzz_library_compile /fsanitize=address
            /fsanitize-coverage=inline-8bit-counters /fsanitize-coverage=edge
            /fsanitize-coverage=trace-cmp /fsanitize-coverage=trace-div /Zi)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        set(cybinarylab_fuzz_compile -fsanitize=address,fuzzer -fno-omit-frame-pointer -g)
        set(cybinarylab_fuzz_link -fsanitize=address,fuzzer)
        set(cybinarylab_fuzz_library_compile -fsanitize=address,fuzzer-no-link -fno-omit-frame-pointer -g)
    else()
        message(FATAL_ERROR "CYBINARYLAB_FUZZ_ENGINE=libfuzzer requires MSVC 2022 or Clang; "
            "use CYBINARYLAB_FUZZ_ENGINE=replay with ${CMAKE_CXX_COMPILER_ID}")
    endif()
elseif(CYBINARYLAB_FUZZ_SANITIZE_REPLAY)
    set(cybinarylab_fuzz_uses_asan ON)
    if(cybinarylab_fuzz_msvc)
        set(cybinarylab_fuzz_compile /fsanitize=address /Zi)
        set(cybinarylab_fuzz_link /INCREMENTAL:NO /DEBUG)
        set(cybinarylab_fuzz_library_compile /fsanitize=address /Zi)
    else()
        set(cybinarylab_fuzz_compile -fsanitize=address,undefined -fno-omit-frame-pointer -g)
        set(cybinarylab_fuzz_link -fsanitize=address,undefined)
        set(cybinarylab_fuzz_library_compile ${cybinarylab_fuzz_compile})
    endif()
endif()

if(cybinarylab_fuzz_uses_asan AND cybinarylab_fuzz_msvc)
    if(CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_CONFIGURATION_TYPES)
        message(WARNING "MSVC AddressSanitizer is incompatible with /RTC1 of the Debug configuration; "
            "build the fuzzers in RelWithDebInfo or Release")
    endif()
endif()

# A static LIEF built without ASan carries annotate_string/annotate_vector=0 mismatch records;
# MSVC refuses to link it with ASan objects unless the STL container annotations are disabled.
# The same applies to an uninstrumented CyBinaryLab library.
set(cybinarylab_fuzz_definitions "")
if(cybinarylab_fuzz_uses_asan AND cybinarylab_fuzz_msvc)
    set(cybinarylab_fuzz_mixed_objects OFF)
    if(NOT CYBINARYLAB_FUZZ_INSTRUMENT_LIBRARY)
        set(cybinarylab_fuzz_mixed_objects ON)
    endif()
    if(CYBINARYLAB_WITH_LIEF AND TARGET LIEF::LIEF)
        get_target_property(cybinarylab_fuzz_lief_type LIEF::LIEF TYPE)
        if(cybinarylab_fuzz_lief_type STREQUAL "STATIC_LIBRARY")
            set(cybinarylab_fuzz_mixed_objects ON)
        endif()
    endif()
    if(cybinarylab_fuzz_mixed_objects)
        set(cybinarylab_fuzz_definitions _DISABLE_STRING_ANNOTATION _DISABLE_VECTOR_ANNOTATION)
        message(STATUS "CyBinaryLab fuzz: linking uninstrumented static code, STL container annotations disabled")
    endif()
endif()

get_target_property(cybinarylab_fuzz_library CyBinaryLab::CyBinaryLab ALIASED_TARGET)
if(cybinarylab_fuzz_library_compile AND CYBINARYLAB_FUZZ_INSTRUMENT_LIBRARY)
    if(cybinarylab_fuzz_library)
        get_target_property(cybinarylab_fuzz_library_type ${cybinarylab_fuzz_library} TYPE)
        if(NOT cybinarylab_fuzz_library_type STREQUAL "STATIC_LIBRARY")
            message(WARNING "Build CyBinaryLab as a static library (BUILD_SHARED_LIBS=OFF) for fuzzing: "
                "coverage from a ${cybinarylab_fuzz_library_type} is not reliable")
        endif()
        target_compile_options(${cybinarylab_fuzz_library} PRIVATE ${cybinarylab_fuzz_library_compile})
        target_compile_definitions(${cybinarylab_fuzz_library} PRIVATE ${cybinarylab_fuzz_definitions})
    else()
        message(WARNING "CyBinaryLab::CyBinaryLab is imported; the library is not instrumented")
    endif()
endif()

# --------------------------------------------------------------------------- seed corpus
add_executable(cybinarylab_fuzz_seed_generator seed_generator.cpp)
target_compile_features(cybinarylab_fuzz_seed_generator PRIVATE cxx_std_20)
add_custom_command(
    OUTPUT "${cybinarylab_fuzz_seed_dir}/seeds.stamp"
    COMMAND cybinarylab_fuzz_seed_generator "${cybinarylab_fuzz_seed_dir}"
    DEPENDS cybinarylab_fuzz_seed_generator
    COMMENT "Generating CyBinaryLab fuzz seeds"
    VERBATIM)
add_custom_target(cybinarylab_fuzz_seeds ALL DEPENDS "${cybinarylab_fuzz_seed_dir}/seeds.stamp")

# ------------------------------------------------------------------------------ harnesses
set(cybinarylab_fuzz_targets zip images scan samples hex text diff fragments volumes rules)
if(CYBINARYLAB_WITH_LIEF)
    list(APPEND cybinarylab_fuzz_targets executable)
endif()

# MSVC links the dynamic ASan runtime; copy it next to the harnesses so they run outside
# a Developer Command Prompt and under ctest.
set(cybinarylab_fuzz_asan_dll "")
if(cybinarylab_fuzz_uses_asan AND cybinarylab_fuzz_msvc)
    get_filename_component(cybinarylab_fuzz_cl_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(cybinarylab_fuzz_asan_name clang_rt.asan_dynamic-x86_64.dll)
    else()
        set(cybinarylab_fuzz_asan_name clang_rt.asan_dynamic-i386.dll)
    endif()
    if(EXISTS "${cybinarylab_fuzz_cl_dir}/${cybinarylab_fuzz_asan_name}")
        set(cybinarylab_fuzz_asan_dll "${cybinarylab_fuzz_cl_dir}/${cybinarylab_fuzz_asan_name}")
    endif()
endif()

enable_testing()
foreach(name IN LISTS cybinarylab_fuzz_targets)
    set(target cybinarylab_fuzz_${name})
    add_executable(${target} fuzz_${name}.cpp fuzz_common.hpp)
    if(CYBINARYLAB_FUZZ_ENGINE STREQUAL "replay")
        target_sources(${target} PRIVATE replay_main.cpp)
    endif()
    target_link_libraries(${target} PRIVATE CyBinaryLab::CyBinaryLab)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_options(${target} PRIVATE ${cybinarylab_fuzz_compile})
    target_compile_definitions(${target} PRIVATE ${cybinarylab_fuzz_definitions})
    target_link_options(${target} PRIVATE ${cybinarylab_fuzz_link})
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
    add_dependencies(${target} cybinarylab_fuzz_seeds)

    if(WIN32)
        set(runtime_dlls "${cybinarylab_fuzz_asan_dll}")
        if(CYBINARYLAB_WITH_LIEF)
            list(APPEND runtime_dlls "$<TARGET_RUNTIME_DLLS:${target}>")
        endif()
        if(runtime_dlls)
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${runtime_dlls} "$<TARGET_FILE_DIR:${target}>"
                COMMAND_EXPAND_LISTS)
        endif()
    endif()

    # Seed corpus replay. libFuzzer binaries run each given file once and exit.
    if(CYBINARYLAB_FUZZ_ENGINE STREQUAL "libfuzzer")
        add_test(NAME ${target}_replay
            COMMAND "${CMAKE_COMMAND}" -DFUZZER=$<TARGET_FILE:${target}>
                "-DSEED_DIRS=${cybinarylab_fuzz_seed_dirs}"
                -P "${CMAKE_CURRENT_LIST_DIR}/replay_libfuzzer.cmake")
    else()
        add_test(NAME ${target}_replay COMMAND ${target} ${cybinarylab_fuzz_seed_dirs})
    endif()
    set_tests_properties(${target}_replay PROPERTIES LABELS "fuzz" TIMEOUT 300)

    # Convenience target: cmake --build <dir> --target cybinarylab_fuzz_<name>_run
    if(CYBINARYLAB_FUZZ_ENGINE STREQUAL "libfuzzer")
        set(work "${CMAKE_CURRENT_BINARY_DIR}/work/${name}")
        add_custom_target(${target}_run
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${work}/corpus" "${work}/artifacts"
            COMMAND ${target} "-max_total_time=${CYBINARYLAB_FUZZ_SECONDS}" -timeout=10 -rss_limit_mb=2048
                "-dict=${cybinarylab_fuzz_dict}" "-artifact_prefix=${work}/artifacts/" -print_final_stats=1
                "${work}/corpus" ${cybinarylab_fuzz_seed_dirs}
            DEPENDS ${target} cybinarylab_fuzz_seeds
            USES_TERMINAL
            VERBATIM)
    endif()
endforeach()
