################################
# TIC-80 studio
################################

set(TIC80LIB_DIR ${CMAKE_SOURCE_DIR}/src)
set(TIC80STUDIO_SRC
    ${TIC80LIB_DIR}/studio/screens/run.c
    ${TIC80LIB_DIR}/studio/screens/menu.c
    ${TIC80LIB_DIR}/studio/screens/mainmenu.c
    ${TIC80LIB_DIR}/studio/screens/start.c
    ${TIC80LIB_DIR}/studio/studio.c
    # The mode machine's decisions: the door, the return target, the run
    # record and the ESC rule, pure over a state value.
    ${TIC80LIB_DIR}/studio/modes.c
    # The state of a launch that came with a cart: every build boots, so this
    # is not editors-only.
    ${TIC80LIB_DIR}/studio/boot.c
    ${TIC80LIB_DIR}/studio/anim.c
    # The cart an app image carries, which `export game` writes and the launch
    # reads: bytes and the core's zipper, with no studio in it.
    ${TIC80LIB_DIR}/studio/embed.c
    # The sound the studio plays, which the menus, the splash and the panels all
    # reach: every build has a reason to hear it.
    ${TIC80LIB_DIR}/studio/sound.c
    # The icon and the cursor every screen draws with: the menu needs both in
    # builds that have no bar and never will.
    ${TIC80LIB_DIR}/studio/ui.c
    # What the machine's keyboard says, which the editors and the console ask
    # about more than any other one thing.
    ${TIC80LIB_DIR}/studio/keyboard.c
    # The pointer and the buttons, beside the state mouse.h already declared.
    ${TIC80LIB_DIR}/studio/mouse.c
    ${TIC80LIB_DIR}/studio/rom.c
    ${TIC80LIB_DIR}/studio/config.c
    ${TIC80LIB_DIR}/studio/fs.c
    ${TIC80LIB_DIR}/studio/cartree.c
    ${TIC80LIB_DIR}/studio/cartfiles.c
    ${TIC80LIB_DIR}/studio/ccompile.c
    ${TIC80LIB_DIR}/ext/md5.c
    ${TIC80LIB_DIR}/ext/json.c
    ${TIC80LIB_DIR}/ext/png.c
)

# net.c serves the console as much as the browser: the version check and the
# site filesystem both go through it, so it stays whenever either is built.
if(BUILD_EDITORS OR BUILD_SURF)
    set(TIC80STUDIO_SRC ${TIC80STUDIO_SRC}
        ${TIC80LIB_DIR}/studio/net.c
    )

    # The account is a native-build feature: the web IDE's own change decides
    # between the pairing and the site session, so the wasm build carries none.
    if(NOT EMSCRIPTEN)
        set(TIC80STUDIO_SRC ${TIC80STUDIO_SRC}
            ${TIC80LIB_DIR}/studio/account.c
        )
    endif()
endif()

if(BUILD_SURF)
    set(TIC80STUDIO_SRC ${TIC80STUDIO_SRC}
        ${TIC80LIB_DIR}/studio/screens/surf.c
    )
endif()

if(BUILD_EDITORS)
    set(TIC80STUDIO_SRC ${TIC80STUDIO_SRC}
        # The bar is the editors' shell: a build without them never draws it.
        ${TIC80LIB_DIR}/studio/menubar.c
        ${TIC80LIB_DIR}/studio/studiomenu.c
        # What the console and the RECENT menu remember between runs.
        ${TIC80LIB_DIR}/studio/lines.c
        ${TIC80LIB_DIR}/studio/recent.c
        ${TIC80LIB_DIR}/studio/meter.c
        # The carts from before each save, and what was not saved.
        ${TIC80LIB_DIR}/studio/backup.c
        # A cart as a folder of text files.
        ${TIC80LIB_DIR}/studio/cartdir.c
        ${TIC80LIB_DIR}/studio/unsaved.c
        # The export commands the bar sends: the name, the suffix and the
        # arguments, tested without the studio.
        ${TIC80LIB_DIR}/studio/export.c
        ${TIC80LIB_DIR}/studio/screens/console.c
        ${TIC80LIB_DIR}/studio/helptext.c
        ${TIC80LIB_DIR}/studio/wiki.c
        ${TIC80LIB_DIR}/studio/screens/wikiscreen.c
        ${TIC80LIB_DIR}/studio/clipboard.c
        ${TIC80LIB_DIR}/studio/editors/code/text.c
        ${TIC80LIB_DIR}/studio/editors/code/find.c
        ${TIC80LIB_DIR}/studio/editors/code/vi.c
        ${TIC80LIB_DIR}/studio/editors/code/minimap.c
        ${TIC80LIB_DIR}/studio/editors/code/picker.c
        ${TIC80LIB_DIR}/studio/editors/code/suggest.c
        ${TIC80LIB_DIR}/studio/editors/code/members.c
        ${TIC80LIB_DIR}/studio/editors/code/membersread.c
        ${TIC80LIB_DIR}/studio/editors/code/langlibs.c
        ${TIC80LIB_DIR}/studio/editors/code/suggestjob.c
        # The TypeScript checker on a thread of its own; a stub without QuickJS
        ${TIC80LIB_DIR}/studio/typecheck.c
        # Where its compiler is, and `install typescript`
        ${TIC80LIB_DIR}/studio/typeckfiles.c
        # The language server client (LuaLS), a process on a thread; a stub where there is none
        ${TIC80LIB_DIR}/studio/lsp.c
        ${TIC80LIB_DIR}/studio/jdoc.c
        ${TIC80LIB_DIR}/studio/editors/code/code.c
        ${TIC80LIB_DIR}/studio/editors/sprite/sprite.c
        ${TIC80LIB_DIR}/studio/editors/map/map.c
        ${TIC80LIB_DIR}/studio/editors/map/world.c
        ${TIC80LIB_DIR}/studio/editors/sfx/sfx.c
        ${TIC80LIB_DIR}/studio/editors/music/music.c
        ${TIC80LIB_DIR}/studio/editors/card/card.c
        ${TIC80LIB_DIR}/ext/history.c
        ${TIC80LIB_DIR}/ext/gif.c
    )
endif()

if(BUILD_PRO)
    set(TIC80STUDIO_SRC ${TIC80STUDIO_SRC}
        ${TIC80LIB_DIR}/studio/project.c)
endif()

set(TIC80_OUTPUT tic80)

add_library(tic80studio STATIC
    ${TIC80STUDIO_SRC}
    ${CMAKE_SOURCE_DIR}/build/assets/cart.png.dat)

target_include_directories(tic80studio
    PRIVATE ${THIRDPARTY_DIR}/jsmn
    PUBLIC ${CMAKE_CURRENT_BINARY_DIR}
    PUBLIC ${TIC80LIB_DIR}
    PUBLIC ${TIC80LIB_DIR}/studio
)

target_link_libraries(tic80studio PUBLIC tic80core PRIVATE zip wave_writer argparse giflib png)

if(BUILD_WITH_RHAI)
    # its license in the help, and an export that has no Rhai
    target_compile_definitions(tic80studio PRIVATE TIC_BUILD_WITH_RHAI)
endif()

# The type checker runs the TypeScript compiler in a QuickJS of its own, on a
# thread: where there is both, and an editor to show the answer.
if(BUILD_EDITORS AND TARGET quickjs AND NOT EMSCRIPTEN AND NOT NINTENDO_3DS AND NOT NINTENDO_SWITCH AND NOT BAREMETALPI)
    target_compile_definitions(tic80studio PRIVATE TIC_TYPECHECK)
    target_link_libraries(tic80studio PRIVATE quickjs zlib)
endif()

# The suggestion box's index of a long text is made on a thread.
if(BUILD_EDITORS AND NOT EMSCRIPTEN AND NOT NINTENDO_3DS AND NOT NINTENDO_SWITCH AND NOT BAREMETALPI)
    find_package(Threads REQUIRED)
    target_compile_definitions(tic80studio PRIVATE TIC_SUGGEST_JOB)
    target_link_libraries(tic80studio PRIVATE Threads::Threads)
endif()

# The language server client starts a process and talks to it on a thread.
if(BUILD_EDITORS AND NOT EMSCRIPTEN AND NOT NINTENDO_3DS AND NOT NINTENDO_SWITCH AND NOT BAREMETALPI AND NOT ANDROID)
    find_package(Threads REQUIRED)
    target_compile_definitions(tic80studio PRIVATE TIC_LSP)
    target_link_libraries(tic80studio PRIVATE Threads::Threads)

    # The server an assistant talks to, `--mcp`: it needs the same threads.
    target_sources(tic80studio PRIVATE
        ${TIC80LIB_DIR}/studio/mcp/mcp.c
        ${TIC80LIB_DIR}/studio/mcp/mcptools.c
        ${TIC80LIB_DIR}/studio/mcp/mcpplay.c
        ${TIC80LIB_DIR}/studio/mcp/mcptext.c
    )
    target_compile_definitions(tic80studio PUBLIC TIC_MCP)
endif()

# C and Rust: the cart's tic80.h, tic80.c and tic80.rs, inside the studio
# (studio/ccompile.c)
include(${CMAKE_SOURCE_DIR}/cmake/cembed.cmake)
tic80_embed_text(${TIC80LIB_DIR}/studio/c/tic80.h ${CMAKE_BINARY_DIR}/c/tic80_h.h Tic80H)
tic80_embed_text(${TIC80LIB_DIR}/studio/c/tic80.c ${CMAKE_BINARY_DIR}/c/tic80_c.h Tic80C)
tic80_embed_text(${TIC80LIB_DIR}/studio/rust/tic80.rs ${CMAKE_BINARY_DIR}/c/tic80_rs.h Tic80Rs)
# and the API's types, for the checkers of the code editor (studio/typecheck.c,
# studio/lsp.c)
tic80_embed_text(${CMAKE_SOURCE_DIR}/templates/typescript/tic80.d.ts ${CMAKE_BINARY_DIR}/c/tic80_dts.h Tic80Dts)
tic80_embed_text(${CMAKE_SOURCE_DIR}/templates/lua/tic80.lua ${CMAKE_BINARY_DIR}/c/tic80_lua.h Tic80Lua)
include(${CMAKE_SOURCE_DIR}/cmake/wiki.cmake)
tic80_embed_wiki(${CMAKE_SOURCE_DIR}/wiki ${CMAKE_BINARY_DIR}/wiki)
target_include_directories(tic80studio PRIVATE ${CMAKE_BINARY_DIR})

if(USE_NAETT)
    target_compile_definitions(tic80studio PRIVATE USE_NAETT)
    target_link_libraries(tic80studio PRIVATE naett)
endif()

if(BUILD_GIT)
    find_package(Threads REQUIRED)
    target_sources(tic80studio PRIVATE ${TIC80LIB_DIR}/studio/git.c)

    # the screen, the pull and the push on a thread, and the login by a code
    if(BUILD_EDITORS)
        target_sources(tic80studio PRIVATE
            ${TIC80LIB_DIR}/studio/gitlink.c
            ${TIC80LIB_DIR}/studio/gitlogin.c
            ${TIC80LIB_DIR}/studio/editors/git/gitscreen.c)
    endif()

    target_link_libraries(tic80studio PRIVATE git Threads::Threads)
endif()

if(BUILD_PRO)
    target_compile_definitions(tic80studio PRIVATE TIC80_PRO)
endif()

if(BUILD_SDLGPU)
    target_compile_definitions(tic80studio PUBLIC CRT_SHADER_SUPPORT)
endif()

if(BUILD_EDITORS)
    target_compile_definitions(tic80studio PUBLIC BUILD_EDITORS)
endif()

if(BUILD_SURF)
    target_compile_definitions(tic80studio PUBLIC BUILD_SURF)
endif()
