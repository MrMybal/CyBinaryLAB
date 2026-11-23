# Replays every seed file through a libFuzzer binary (ctest driver for CYBINARYLAB_FUZZ_ENGINE=libfuzzer).
# Given only files, libFuzzer executes each of them once and exits; given directories it would
# start fuzzing and write into the first one, which a test must not do.
#   cmake -DFUZZER=<binary> "-DSEED_DIRS=<dir>;<dir>" -P replay_libfuzzer.cmake

if(NOT FUZZER OR NOT SEED_DIRS)
    message(FATAL_ERROR "FUZZER and SEED_DIRS are required")
endif()

set(inputs "")
foreach(directory IN LISTS SEED_DIRS)
    if(NOT IS_DIRECTORY "${directory}")
        message(FATAL_ERROR "Seed directory not found: ${directory}")
    endif()
    file(GLOB_RECURSE found LIST_DIRECTORIES false "${directory}/*")
    list(APPEND inputs ${found})
endforeach()
list(SORT inputs)
list(LENGTH inputs count)
if(count EQUAL 0)
    message(FATAL_ERROR "No seed input found in ${SEED_DIRS}")
endif()

execute_process(COMMAND "${FUZZER}" -timeout=60 ${inputs} RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${FUZZER} failed on the seed corpus (${result})")
endif()
message(STATUS "Replayed ${count} seed input(s) through ${FUZZER}")
