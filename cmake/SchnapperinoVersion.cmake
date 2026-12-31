# This script will set the following variables:
# SCHNAPPERINO_VERSION
#   The version people see, taken from the release tag: "v1.0". Builds after a
#   release also say how far they are ahead of it: "v1.0-3-g1a2b3c4". It's
#   "dev" without a git repository or tag.
#   The version of the Chatterino code underneath stays the project's VERSION:
#   services and plugins go by that one.
# SCHNAPPERINO_VERSION_NUMBER
#   The same without the "v"
# SCHNAPPERINO_VERSION_COMMAS
#   The four numbers Windows wants in the file details: "1,0,0,0"

find_package(Git QUIET)

set(SCHNAPPERINO_VERSION "")
if (GIT_EXECUTABLE)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} describe --tags --match "v[1-9]*"
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE SCHNAPPERINO_VERSION
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
endif ()
if (NOT SCHNAPPERINO_VERSION)
    set(SCHNAPPERINO_VERSION "dev")
endif ()

string(REGEX REPLACE "^v" "" SCHNAPPERINO_VERSION_NUMBER "${SCHNAPPERINO_VERSION}")
if (SCHNAPPERINO_VERSION_NUMBER MATCHES "^([0-9]+)\\.([0-9]+)(\\.([0-9]+))?")
    set(_patch 0)
    if (CMAKE_MATCH_4)
        set(_patch ${CMAKE_MATCH_4})
    endif ()
    set(SCHNAPPERINO_VERSION_COMMAS "${CMAKE_MATCH_1},${CMAKE_MATCH_2},${_patch},0")
else ()
    set(SCHNAPPERINO_VERSION_COMMAS "0,0,0,0")
endif ()

message(STATUS "Schnapperino version: ${SCHNAPPERINO_VERSION}")
