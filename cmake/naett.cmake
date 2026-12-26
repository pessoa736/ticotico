################################
# naett
################################

if(NINTENDO_3DS OR NINTENDO_SWITCH OR EMSCRIPTEN OR BAREMETALPI)
    set(USE_NAETT FALSE)
else()
    set(USE_NAETT TRUE)
endif()

# On Linux, naett requires curl. Disable naett if curl is not found.
if(LINUX)
    find_package(CURL)
    if(NOT CURL_FOUND)
        set(USE_NAETT FALSE)
    endif()
endif()

if(PREFER_SYSTEM_LIBRARIES)
    find_path(naett_INCLUDE_DIR NAMES naett.h)
    find_library(naett_LIBRARY NAMES naett)
    if(naett_INCLUDE_DIR AND naett_LIBRARY)
        add_library(naett UNKNOWN IMPORTED GLOBAL)
        set_target_properties(naett PROPERTIES
            IMPORTED_LOCATION "${naett_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${naett_INCLUDE_DIR}"
        )
        message(STATUS "Use system library: naett")
        set(USE_NAETT TRUE)
        return()
    else()
        message(WARNING "System library naett not found")
    endif()
endif()

# A desktop build that lost curl has no network layer at all, and the client only reports "file downloading error" (issue #3033).
if(LINUX AND NOT USE_NAETT)
    message(WARNING "no libcurl: this build has no network, so every download fails with \"file downloading error\" (export html/win/mac, the carts browser). Install the curl dev package (libcurl4-openssl-dev on Debian/Ubuntu).")
endif()

if(USE_NAETT)
    set(NAETT_SRC ${THIRDPARTY_DIR}/naett/naett.c)

    # naett has a mistake on each of these two systems (patches/README.md), and
    # the build takes a corrected copy. git looks for no repository here, so the
    # build folder can be anywhere.
    if(ANDROID)
        set(NAETT_PATCH naett-android-method.patch)
    elseif(LINUX AND GIT_EXECUTABLE)
        set(NAETT_PATCH naett-linux-exit.patch)
    endif()

    if(NAETT_PATCH)
        set(NAETT_BUILD_ROOT ${CMAKE_CURRENT_BINARY_DIR}/vendor/naett)
        configure_file(${NAETT_SRC} ${NAETT_BUILD_ROOT}/naett.c COPYONLY)
        execute_process(
            COMMAND ${CMAKE_COMMAND} -E env GIT_CEILING_DIRECTORIES=${CMAKE_CURRENT_BINARY_DIR}/vendor
                    ${GIT_EXECUTABLE} apply --ignore-whitespace ${CMAKE_SOURCE_DIR}/patches/${NAETT_PATCH}
            WORKING_DIRECTORY ${NAETT_BUILD_ROOT}
            COMMAND_ERROR_IS_FATAL ANY
        )
        set(NAETT_SRC ${NAETT_BUILD_ROOT}/naett.c)
    endif()

    add_library(naett STATIC ${NAETT_SRC})
    target_include_directories(naett PUBLIC ${THIRDPARTY_DIR}/naett)

    if(WIN32)
        target_link_libraries(naett INTERFACE winhttp)
    elseif(LINUX)
        target_include_directories(naett PRIVATE ${CURL_INCLUDE_DIRS})
        target_link_libraries(naett ${CURL_LIBRARIES} pthread)
    elseif(APPLE)
        target_link_libraries(naett
            "-framework Cocoa")
    endif()
endif()
