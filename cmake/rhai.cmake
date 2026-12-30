################################
# RHAI
################################

# Rhai is in Rust, so this is the one language that needs more than a C
# compiler: cargo, which takes its packages from crates.io, at the versions
# of src/api/rhai/Cargo.lock. That is why it is not part of BUILD_WITH_ALL.
option(BUILD_WITH_RHAI "Rhai Enabled, needs cargo" OFF)
message("BUILD_WITH_RHAI: ${BUILD_WITH_RHAI}")

if(BUILD_WITH_RHAI)

    find_program(CARGO cargo HINTS $ENV{HOME}/.cargo/bin $ENV{USERPROFILE}/.cargo/bin)

    if(NOT CARGO)
        message(FATAL_ERROR "BUILD_WITH_RHAI needs Rust: https://rustup.rs")
    endif()

    # The target is the C compiler's, or its objects don't link with these.
    if(NOT RHAI_TARGET)
        if(MSVC)
            string(TOLOWER "${CMAKE_C_COMPILER_ARCHITECTURE_ID}" RHAI_ARCH)
            if(RHAI_ARCH STREQUAL "x64")
                set(RHAI_TARGET x86_64-pc-windows-msvc)
            elseif(RHAI_ARCH STREQUAL "x86")
                set(RHAI_TARGET i686-pc-windows-msvc)
            elseif(RHAI_ARCH MATCHES "^arm64")
                set(RHAI_TARGET aarch64-pc-windows-msvc)
            endif()
        elseif(MINGW)
            if(CMAKE_SIZEOF_VOID_P EQUAL 8)
                set(RHAI_TARGET x86_64-pc-windows-gnu)
            else()
                set(RHAI_TARGET i686-pc-windows-gnu)
            endif()
        elseif(APPLE AND NOT IOS)
            set(RHAI_ARCH ${CMAKE_OSX_ARCHITECTURES})
            if(NOT RHAI_ARCH)
                set(RHAI_ARCH ${CMAKE_SYSTEM_PROCESSOR})
            endif()
            if(RHAI_ARCH STREQUAL "arm64")
                set(RHAI_TARGET aarch64-apple-darwin)
            elseif(RHAI_ARCH STREQUAL "x86_64")
                set(RHAI_TARGET x86_64-apple-darwin)
            endif()
        elseif(LINUX AND NOT CMAKE_CROSSCOMPILING)
            execute_process(COMMAND ${CARGO} -vV OUTPUT_VARIABLE RHAI_CARGO)
            string(REGEX MATCH "host: ([^\n]+)" RHAI_CARGO "${RHAI_CARGO}")
            set(RHAI_TARGET ${CMAKE_MATCH_1})
        endif()
    endif()

    if(NOT RHAI_TARGET)
        message(FATAL_ERROR "Rhai isn't built for this system yet; -DRHAI_TARGET=<rustc's name of it> tries")
    endif()

    message(STATUS "Rhai for ${RHAI_TARGET}")

    set(RHAI_DIR ${CMAKE_SOURCE_DIR}/src/api/rhai)
    set(RHAI_BUILD_DIR ${CMAKE_BINARY_DIR}/rhai)
    set(RHAI_LIB ${RHAI_BUILD_DIR}/${RHAI_TARGET}/release/${CMAKE_STATIC_LIBRARY_PREFIX}tic80rhai${CMAKE_STATIC_LIBRARY_SUFFIX})
    set(RHAI_CARGO_ENV)

    if(MSVC)
        # rustc's own library is there already, by another name
        set(RHAI_LIB ${RHAI_BUILD_DIR}/${RHAI_TARGET}/release/tic80rhai.lib)

        if(CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "^MultiThreaded" AND NOT CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL$")
            set(RHAI_CARGO_ENV RUSTFLAGS=-Ctarget-feature=+crt-static)
        endif()
    elseif(APPLE AND CMAKE_OSX_DEPLOYMENT_TARGET)
        set(RHAI_CARGO_ENV MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET})
    endif()

    file(GLOB RHAI_SRC CONFIGURE_DEPENDS ${RHAI_DIR}/src/*.rs)

    add_custom_command(
        OUTPUT ${RHAI_LIB}
        COMMAND ${CMAKE_COMMAND} -E env ${RHAI_CARGO_ENV}
            ${CARGO} build --release --locked --target ${RHAI_TARGET} --target-dir ${RHAI_BUILD_DIR}
        WORKING_DIRECTORY ${RHAI_DIR}
        DEPENDS ${RHAI_SRC} ${RHAI_DIR}/Cargo.toml ${RHAI_DIR}/Cargo.lock
        COMMENT "Building Rhai with cargo"
        VERBATIM
    )

    add_custom_target(rhai_engine DEPENDS ${RHAI_LIB})

    add_library(rhai ${TIC_RUNTIME} ${CMAKE_SOURCE_DIR}/src/api/rhai.c ${CMAKE_SOURCE_DIR}/src/api/parse_note.c)
    add_dependencies(rhai rhai_engine)

    if(NOT BUILD_STATIC)
        set_target_properties(rhai PROPERTIES PREFIX "")
    else()
        target_compile_definitions(rhai INTERFACE TIC_BUILD_WITH_RHAI=1)
    endif()

    target_link_libraries(rhai PRIVATE runtime ${RHAI_LIB})

    # what Rust's own library asks for (rustc --print native-static-libs)
    if(WIN32)
        # a cart's functions call each other as deep as the stack is, and 1 MB
        # is for 200 of them; the other systems have 8
        if(MSVC)
            target_link_libraries(rhai PRIVATE -STACK:8388608)
        else()
            target_link_libraries(rhai PRIVATE -Wl,--stack,8388608)
        endif()

        target_link_libraries(rhai PRIVATE kernel32 ntdll userenv ws2_32 dbghelp synchronization)
    elseif(UNIX AND NOT APPLE)
        target_link_libraries(rhai PRIVATE pthread m dl gcc_s)
    endif()

    target_include_directories(rhai PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)

endif()
