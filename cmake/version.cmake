# The version comes from the newest v* tag: 25.1.0 for a build of the tag itself, 25.1.0-<commit> for one past it
#   MF_VERSION_NUMBER   the numbers of the tag, 25.1.0
#   MF_VERSION          the version shown to players and in package names
#   MF_COMMIT           the commit, short
execute_process(COMMAND git describe --tags --long --abbrev=8 --match "v[0-9]*" WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE MF_DESCRIBED OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(MF_DESCRIBED MATCHES "^v(([0-9]+(\\.[0-9]+)*).*)-([0-9]+)-g([0-9a-f]+)$")
    set(MF_VERSION ${CMAKE_MATCH_1})
    set(MF_VERSION_NUMBER ${CMAKE_MATCH_2})
    set(MF_COMMIT ${CMAKE_MATCH_5})
    if(NOT CMAKE_MATCH_4 EQUAL 0)
        string(APPEND MF_VERSION -${MF_COMMIT})
    endif()
else()
    message(WARNING "No v* tag found, the version is unknown. A shallow clone has no tags: git fetch --tags --unshallow")
    set(MF_VERSION_NUMBER 0.0.0)
    set(MF_VERSION 0.0.0-unknown)
    set(MF_COMMIT unknown)
endif()
message(STATUS "Version ${MF_VERSION}")

configure_file(${CMAKE_SOURCE_DIR}/cmake/mf_version.h.in ${CMAKE_BINARY_DIR}/generated/mf_version.h @ONLY)
include_directories(${CMAKE_BINARY_DIR}/generated)

# a new commit or tag configures again
foreach(MF_GIT_PATH logs/HEAD refs/tags packed-refs)
    execute_process(COMMAND git rev-parse --git-path ${MF_GIT_PATH} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE MF_GIT_FILE OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    get_filename_component(MF_GIT_FILE "${MF_GIT_FILE}" ABSOLUTE BASE_DIR ${CMAKE_SOURCE_DIR})
    if(EXISTS ${MF_GIT_FILE})
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${MF_GIT_FILE})
    endif()
endforeach()
