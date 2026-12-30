# Writes INPUT into OUTPUT as `static const char NAME[]`, zero-terminated, at
# configure time: studio/ccompile.c embeds the cart's tic80.h,
# tic80.c and tic80.rs this way.
function(tic80_embed_text INPUT OUTPUT NAME)
    file(READ ${INPUT} HEX HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," BYTES "${HEX}")
    # the same bytes from a checkout with CRLF: they go into the cart's hash
    string(REPLACE "0x0d,0x0a," "0x0a," BYTES "${BYTES}")
    string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n" BYTES "${BYTES}")
    file(WRITE ${OUTPUT}.tmp "// Generated from ${INPUT}; do not edit.\nstatic const char ${NAME}[] = {\n${BYTES}0x00};\n")
    # rewritten only when it changes, so nothing rebuilds for nothing
    configure_file(${OUTPUT}.tmp ${OUTPUT} COPYONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${INPUT})
endfunction()
