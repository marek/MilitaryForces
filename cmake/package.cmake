# cpack writes militaryforces-<version>-<platform> archives into dist/: the game, the dedicated server
# and the game paks, laid out so the folder runs as it is.
set(MF_DATA_DIR "${CMAKE_SOURCE_DIR}/../assets/build/mfdata" CACHE PATH "Folder with the built game paks (assets repository, build.py)")

if(NOT MF_PLATFORM)
    string(TOLOWER "${CMAKE_SYSTEM_NAME}" MF_PLATFORM)
    if(NOT WIN32)
        if(ARCH STREQUAL "arm64")
            string(APPEND MF_PLATFORM "-arm")
        else()
            string(APPEND MF_PLATFORM "-x86")
        endif()
    endif()
endif()
set(MF_PLATFORM "${MF_PLATFORM}" CACHE STRING "Platform name used for the package file")

# plain copies: nothing is relinked, so the signatures made by the build stay valid
if(APPLE AND BUILD_MACOS_APP)
    install(DIRECTORY $<TARGET_BUNDLE_DIR:${CLIENT_NAME}> DESTINATION . USE_SOURCE_PERMISSIONS)
else()
    install(PROGRAMS $<TARGET_FILE:${CLIENT_NAME}> DESTINATION .)
    foreach(RENDERER IN LISTS MF_RENDERERS)
        install(PROGRAMS $<TARGET_FILE:${RENDERER}> DESTINATION .)
    endforeach()
    # not recursive, cpack also builds its package below this folder
    if(WIN32)
        install(CODE "file(GLOB MF_DLLS \"$<TARGET_FILE_DIR:${CLIENT_NAME}>/*.dll\")
            list(FILTER MF_DLLS EXCLUDE REGEX \"/renderer_[^/]*$\")
            file(INSTALL \${MF_DLLS} DESTINATION \"\${CMAKE_INSTALL_PREFIX}\" TYPE PROGRAM)")
    endif()
    foreach(LIB IN LISTS MF_BUNDLED_LIBS)
        install(PROGRAMS $<TARGET_FILE_DIR:${CLIENT_NAME}>/${LIB} DESTINATION .)
    endforeach()
endif()
install(PROGRAMS $<TARGET_FILE:${DEDICATED_NAME}> DESTINATION .)

set(MF_DATA_DEST mfdata)
if(APPLE AND BUILD_MACOS_APP)
    set(MF_DATA_DEST ${CLIENT_NAME}.app/Contents/Resources/mfdata)
endif()
# q3_* paks are never packaged
install(DIRECTORY ${MF_DATA_DIR}/ DESTINATION ${MF_DATA_DEST} OPTIONAL
    FILES_MATCHING PATTERN "*.pk3" PATTERN "assets.json" PATTERN "q3_*" EXCLUDE)
if(APPLE AND BUILD_MACOS_APP)
    # the signature covers mfdata
    install(CODE "execute_process(COMMAND codesign --force --sign \"${MF_SIGN_IDENTITY}\"
        \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CLIENT_NAME}.app\" COMMAND_ERROR_IS_FATAL ANY)")
endif()
# licences for the code, art and libraries
install(FILES ${CMAKE_SOURCE_DIR}/COPYING.txt DESTINATION .)
install(FILES ${MF_DATA_DIR}/LICENSE-ART.txt DESTINATION . OPTIONAL)
install(DIRECTORY ${MF_DATA_DIR}/licenses/ DESTINATION licenses OPTIONAL)
foreach(LIB libogg-1.3.6 libvorbis-1.3.7)
    install(FILES ${SOURCE_DIR}/thirdparty/${LIB}/COPYING DESTINATION licenses/${LIB})
endforeach()
if(USE_SEALED_PACKS)
    install(FILES ${SODIUM_SOURCE}/LICENSE DESTINATION licenses/libsodium-${SODIUM_VERSION})
endif()
install(FILES ${SOURCE_DIR}/thirdparty/jpeg-9f/README DESTINATION licenses/jpeg-9f)
install(FILES ${SOURCE_DIR}/thirdparty/opus-1.5.2/include/opus.h DESTINATION licenses/opus-1.5.2)     # its licence is at the top
foreach(PREFIX IN LISTS CMAKE_PREFIX_PATH)
    install(DIRECTORY ${PREFIX}/share/licenses/ DESTINATION licenses OPTIONAL)
endforeach()
if(MINGW)
    foreach(LIB brotli bzip2 freetype gettext-runtime glib2 graphite2 harfbuzz libgcc libiconv libpng libwinpthread pcre2 zlib)
        install(DIRECTORY ${MF_COMPILER_BIN}/../share/licenses/${LIB} DESTINATION licenses OPTIONAL)
    endforeach()
endif()

# do not package encrypted pk3s if this build cannot read them
if(NOT MF_SEALED_PACKS)
    file(GLOB MF_OUR_PAKS "${MF_DATA_DIR}/mf_*.pk3" "${MF_DATA_DIR}/mk_*.pk3")
    foreach(MF_PAK IN LISTS MF_OUR_PAKS)
        file(READ "${MF_PAK}" MF_PAK_MAGIC LIMIT 8 HEX)
        if(MF_PAK_MAGIC STREQUAL "4d465345414c4544")        # "MFSEALED"
            message(FATAL_ERROR "${MF_PAK} is sealed and this build cannot read it: it needs USE_SEALED_PACKS")
        endif()
    endforeach()
endif()

# Linux also gets a .deb: everything in /opt/militaryforces, and symlinks to it for the commands in /usr/bin and the
# entry in the applications menu; those only go into the .deb, the .zip runs from its own folder
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(DEB_OPT /opt/militaryforces)
    set(DEB_LINKS ${CMAKE_BINARY_DIR}/deb_links)
    file(MAKE_DIRECTORY ${DEB_LINKS})
    file(CREATE_LINK ${DEB_OPT}/${CLIENT_NAME} ${DEB_LINKS}/militaryforces SYMBOLIC)
    file(CREATE_LINK ${DEB_OPT}/${DEDICATED_NAME} ${DEB_LINKS}/militaryforces-server SYMBOLIC)
    file(CREATE_LINK ${DEB_OPT}/militaryforces.desktop ${DEB_LINKS}/militaryforces.desktop SYMBOLIC)
    file(CREATE_LINK ${DEB_OPT}/militaryforces.png ${DEB_LINKS}/militaryforces.png SYMBOLIC)

    install(FILES ${CMAKE_SOURCE_DIR}/misc/linux/militaryforces.desktop ${CMAKE_SOURCE_DIR}/misc/linux/militaryforces.png
        DESTINATION . COMPONENT deb)
    install(FILES ${DEB_LINKS}/militaryforces ${DEB_LINKS}/militaryforces-server DESTINATION /usr/bin COMPONENT deb)
    install(FILES ${DEB_LINKS}/militaryforces.desktop DESTINATION /usr/share/applications COMPONENT deb)
    install(FILES ${DEB_LINKS}/militaryforces.png DESTINATION /usr/share/icons/hicolor/64x64/apps COMPONENT deb)
endif()

set(CPACK_PACKAGE_NAME militaryforces)
set(CPACK_PACKAGE_FILE_NAME militaryforces-${MF_VERSION}-${MF_PLATFORM})
set(CPACK_PACKAGE_VENDOR "Military Forces")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Military Forces: air, land and sea combat")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(CPACK_GENERATOR "ZIP;DEB")
else()
    set(CPACK_GENERATOR ZIP)
endif()

set(CPACK_DEBIAN_FILE_NAME ${CPACK_PACKAGE_FILE_NAME}.deb)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Marek Kudlacz <marek@kudlacz.com>")
set(CPACK_DEBIAN_PACKAGE_SECTION games)
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/marek/MilitaryForces")
# what the binaries need from the system is found from them (the libraries beside the game are left out); curl is
# opened at run time, for the game data and for downloads from servers
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS ${CMAKE_BINARY_DIR})
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "libcurl4")
# the .deb-only files are left out of the .zip by package_generator.cmake
set(CPACK_COMPONENTS_ALL Unspecified deb)
set(CPACK_PROJECT_CONFIG_FILE ${CMAKE_SOURCE_DIR}/cmake/utils/package_generator.cmake)
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
set(CPACK_MF_DIST_DIR ${CMAKE_SOURCE_DIR}/dist)
set(CPACK_MF_SOURCE_DIR ${CMAKE_SOURCE_DIR})
set(CPACK_POST_BUILD_SCRIPTS ${CMAKE_SOURCE_DIR}/cmake/utils/collect_dist.cmake)
include(CPack)
