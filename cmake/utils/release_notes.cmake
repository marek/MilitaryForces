# Writes <DIST>/RELEASE_NOTES.md: the packages in DIST grouped by operating system, as links to the files of
# the GitHub release TAG. DIST/assets.json lists the paks that the game downloads itself. Run as: cmake -DDIST=<folder> -DTAG=<tag> -P release_notes.cmake
if(NOT REPOSITORY)
    set(REPOSITORY marek/MilitaryForces)
endif()
file(GLOB PACKAGES RELATIVE ${DIST} ${DIST}/militaryforces-*)
list(SORT PACKAGES)
set(NOTES "## Downloads\n")
foreach(GROUP "macOS|darwin" "Windows|windows" "Linux|linux")
    string(REPLACE "|" ";" GROUP "${GROUP}")
    list(GET GROUP 0 TITLE)
    list(GET GROUP 1 KEY)
    set(LINES "")
    foreach(PACKAGE IN LISTS PACKAGES)
        if(NOT PACKAGE MATCHES "-${KEY}")
            continue()
        endif()
        file(SIZE ${DIST}/${PACKAGE} BYTES)
        math(EXPR MB "(${BYTES} + 524288) / 1048576")
        set(KIND "")
        if(PACKAGE MATCHES "-arm\\." AND KEY STREQUAL "darwin")
            set(KIND " (Apple silicon)")
        elseif(PACKAGE MATCHES "-arm\\.")
            set(KIND " (ARM 64-bit)")
        elseif(PACKAGE MATCHES "-x86\\.")
            set(KIND " (Intel / AMD 64-bit)")
        endif()
        if(PACKAGE MATCHES "\\.deb$")
            string(APPEND KIND ", Debian / Ubuntu package")
        endif()
        string(APPEND LINES "- [${PACKAGE}](https://github.com/${REPOSITORY}/releases/download/${TAG}/${PACKAGE})${KIND}, ${MB} MB\n")
    endforeach()
    if(LINES)
        string(APPEND NOTES "\n### ${TITLE}\n\n${LINES}")
    endif()
endforeach()
if(EXISTS ${DIST}/assets.json)
    file(READ ${DIST}/assets.json ASSETS)
    string(JSON COUNT LENGTH "${ASSETS}" assets)
    set(LINKS "")
    set(TOTAL 0)
    math(EXPR LAST "${COUNT} - 1")
    foreach(I RANGE ${LAST})
        string(JSON NAME GET "${ASSETS}" assets ${I} name)
        string(JSON URL GET "${ASSETS}" assets ${I} url)
        string(JSON BYTES GET "${ASSETS}" assets ${I} size)
        math(EXPR MB "(${BYTES} + 524288) / 1048576")
        string(APPEND LINKS "- [${NAME}](${URL}), ${MB} MB\n")
        math(EXPR TOTAL "${TOTAL} + ${BYTES}")
    endforeach()
    math(EXPR MB "(${TOTAL} + 524288) / 1048576")
    string(APPEND NOTES "
### Game data

The game downloads another ${MB} MB on the first start. You can also download these files yourself:

${LINKS}
Put them into this folder. Create it if it does not exist.

| System | Folder |
|---|---|
| Windows | `Documents\\My Games\\Military Forces\\mfdata` |
| macOS | `~/Library/Application Support/Military Forces/mfdata` |
| Linux | `~/.local/share/MilitaryForces/mfdata` |
")
endif()
file(WRITE ${DIST}/RELEASE_NOTES.md "${NOTES}")
