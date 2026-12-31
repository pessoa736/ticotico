# The pages of wiki/ inside the program, in the order of its _Sidebar.md: a header
# for each one, and wiki/pages.h with the table of them (studio/wiki.c). The page
# "Reference" has no file: the console writes it (`export help`).
include(${CMAKE_SOURCE_DIR}/cmake/cembed.cmake)

function(tic80_embed_wiki FOLDER OUTPUT)
    file(STRINGS ${FOLDER}/_Sidebar.md LINES)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${FOLDER}/_Sidebar.md)

    set(INDEX 0)
    set(GROUP "")
    set(INCLUDES "")
    set(ROWS "")

    foreach(LINE IN LISTS LINES)
        # CMake reads [[ ]] in a list as one item, so the marks go first
        string(REPLACE "[" "<" LINE "${LINE}")
        string(REPLACE "]" ">" LINE "${LINE}")

        if(LINE MATCHES "<<(.*)>>")
            set(NAME "${CMAKE_MATCH_1}")
            string(REPLACE " " "-" FILE "${NAME}")

            if(NAME STREQUAL "Reference")
                set(TEXT "NULL")
            else()
                tic80_embed_text(${FOLDER}/${FILE}.md ${OUTPUT}/page${INDEX}.h WikiPage${INDEX})
                string(APPEND INCLUDES "#include \"page${INDEX}.h\"\n")
                set(TEXT "WikiPage${INDEX}")
            endif()

            if(GROUP)
                string(APPEND ROWS "    {\"${NAME}\", ${TEXT}, \"${GROUP}\"},\n")
            else()
                string(APPEND ROWS "    {\"${NAME}\", ${TEXT}, NULL},\n")
            endif()

            set(GROUP "")
            math(EXPR INDEX "${INDEX} + 1")
        elseif(LINE MATCHES "\\*\\*(.*)\\*\\*")
            set(GROUP "${CMAKE_MATCH_1}")
        endif()
    endforeach()

    file(WRITE ${OUTPUT}/pages.h.tmp "// Generated from ${FOLDER}/_Sidebar.md; do not edit.\n${INCLUDES}\nstatic WikiPage Pages[] = {\n${ROWS}};\n")
    configure_file(${OUTPUT}/pages.h.tmp ${OUTPUT}/pages.h COPYONLY)
endfunction()
