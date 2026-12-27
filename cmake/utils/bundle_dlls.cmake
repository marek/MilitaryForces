# bundle_dlls.cmake: run with -DBINARY=<the renderer library just linked> -DFOLDER=<the folder holding the executable>
# -DSEARCH=<folder with the compiler's libraries> -DOBJDUMP=<objdump>
#
# Copies all DLLs that are not part of Windows, including the ones they depend on

cmake_policy(VERSION 3.20)
if(POLICY CMP0207)
    cmake_policy(SET CMP0207 NEW)
endif()
set(CMAKE_GET_RUNTIME_DEPENDENCIES_PLATFORM "windows+pe")
set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL "objdump")
set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND "${OBJDUMP}")
file(GET_RUNTIME_DEPENDENCIES
    LIBRARIES "${BINARY}"
    RESOLVED_DEPENDENCIES_VAR NEEDED
    UNRESOLVED_DEPENDENCIES_VAR MISSING
    DIRECTORIES "${FOLDER}" "${SEARCH}"
    # SDL2.dll is copied with the game itself
    PRE_EXCLUDE_REGEXES "^api-ms-" "^ext-ms-" "^[Ss][Dd][Ll]2\\.dll$"
    POST_EXCLUDE_REGEXES "[/\\\\][Ss][Yy][Ss][Tt][Ee][Mm]32[/\\\\]")
# renderers are linked in parallel and copy the same DLLs
file(LOCK "${FOLDER}/bundle.lock" GUARD PROCESS)
foreach(LIBRARY IN LISTS NEEDED)
    get_filename_component(NAME "${LIBRARY}" NAME)
    if(NOT EXISTS "${FOLDER}/${NAME}")
        file(COPY "${LIBRARY}" DESTINATION "${FOLDER}")
        message(STATUS "bundle: ${NAME}")
    endif()
endforeach()
if(MISSING)
    message(WARNING "bundle: cannot find ${MISSING}")
endif()
