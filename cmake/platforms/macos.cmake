if(NOT APPLE)
    return()
endif()

if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET 13.3)
endif()

enable_language(OBJCXX)

# Intel Macs: the compiler searches /usr/local/include (Homebrew) before the folders of imported libraries, so deps/
# has to be an ordinary include folder
set(CMAKE_NO_SYSTEM_FROM_IMPORTED ON)

list(APPEND SYSTEM_PLATFORM_SOURCES ${SOURCE_DIR}/sys/sys_osx.mm)
list(APPEND CLIENT_DEFINITIONS GL_SILENCE_DEPRECATION)
list(APPEND COMMON_LIBRARIES "-framework Cocoa")

# the static libraries come in more than once (ogg through vorbis and opus, zlib through minizip);
# the Xcode 15 linker warns about each repeat, which is harmless
include(CheckLinkerFlag)
check_linker_flag(CXX "-Wl,-no_warn_duplicate_libraries" HAVE_NO_WARN_DUPLICATE_LIBRARIES)
if(HAVE_NO_WARN_DUPLICATE_LIBRARIES)
    add_link_options("-Wl,-no_warn_duplicate_libraries")
endif()

option(BUILD_MACOS_APP "Deploy as a macOS .app" ON)

set(MACOS_ICON_PATH ${CMAKE_SOURCE_DIR}/misc/macos/mfq3.icns)
set(MACOS_BUNDLE_ID org.militaryforces.${CLIENT_NAME})

if(BUILD_MACOS_APP)
    set(CLIENT_EXECUTABLE_OPTIONS MACOSX_BUNDLE)
endif()

function(finish_macos_app)
    get_filename_component(MACOS_ICON_FILE ${MACOS_ICON_PATH} NAME)

    set(MACOS_APP_BUNDLE_NAME "Military Forces")
    set(MACOS_APP_EXECUTABLE_NAME ${CLIENT_NAME})
    set(MACOS_APP_GUI_IDENTIFIER ${MACOS_BUNDLE_ID})
    set(MACOS_APP_ICON_FILE ${MACOS_ICON_FILE})
    set(MACOS_APP_SHORT_VERSION_STRING ${PROJECT_VERSION})
    set(MACOS_APP_BUNDLE_VERSION ${PROJECT_VERSION})
    set(MACOS_APP_DEPLOYMENT_TARGET ${CMAKE_OSX_DEPLOYMENT_TARGET})
    set(MACOS_APP_COPYRIGHT "")

    configure_file(${CMAKE_SOURCE_DIR}/cmake/Info.plist.in
        ${CMAKE_BINARY_DIR}/Info.plist @ONLY)

    set_target_properties(${CLIENT_NAME} PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_BINARY_DIR}/Info.plist)

    set(RESOURCES_DIR $<TARGET_FILE_DIR:${CLIENT_NAME}>/../Resources)
    add_custom_command(TARGET ${CLIENT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory ${RESOURCES_DIR}
        COMMAND ${CMAKE_COMMAND} -E copy ${MACOS_ICON_PATH} ${RESOURCES_DIR})
endfunction()
