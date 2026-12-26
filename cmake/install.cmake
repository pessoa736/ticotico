################################
# Install
################################

set(CPACK_PACKAGE_NAME "Ticotico")
set(CPACK_PACKAGE_VENDOR "Ticotico")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Fantasy computer for making, playing and sharing tiny games.")
set(CPACK_PACKAGE_VERSION_MAJOR "${VERSION_MAJOR}")
set(CPACK_PACKAGE_VERSION_MINOR "${VERSION_MINOR}")
set(CPACK_PACKAGE_VERSION_PATCH "${VERSION_REVISION}")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "Ticotico")

if (APPLE)

    set(CPACK_GENERATOR "Bundle")
    set(CPACK_BUNDLE_NAME "ticotico")

    configure_file(${CMAKE_SOURCE_DIR}/build/macosx/ticotico.plist.in ${CMAKE_SOURCE_DIR}/build/macosx/ticotico.plist)
    set(CPACK_BUNDLE_PLIST ${CMAKE_SOURCE_DIR}/build/macosx/ticotico.plist)

    set(CPACK_BUNDLE_ICON ${CMAKE_SOURCE_DIR}/build/macosx/ticotico.icns)
    set(CPACK_BUNDLE_STARTUP_COMMAND "${CMAKE_BINARY_DIR}/bin/ticotico")

    install(CODE "set(CMAKE_INSTALL_LOCAL_ONLY true)")
    include(CPack)
elseif (LINUX)
    set(CPACK_GENERATOR "DEB")
    set(CPACK_DEBIAN_PACKAGE_NAME "ticotico")
    set(CPACK_DEBIAN_FILE_NAME "ticotico.deb")
    set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/pessoa736/ticotico")
    set(CPACK_DEBIAN_PACKAGE_VERSION ${PROJECT_VERSION})
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "pessoa736 <pessoa736@users.noreply.github.com>")
    set(CPACK_DEBIAN_PACKAGE_SECTION "education")

    # The desktop entry, its icon and the mime type belong to the app, not to
    # the layer; a build with no layer at all has no binary to install.
    if(TARGET ${TIC80_TARGET})

        configure_file("${PROJECT_SOURCE_DIR}/build/linux/ticotico.desktop.in" "${PROJECT_SOURCE_DIR}/build/linux/ticotico.desktop")

        install(TARGETS ${TIC80_TARGET} DESTINATION bin)

        set(TIC80_DESKTOP_DIR       "share/applications/")
        set(TIC80_MIME_DIR          "share/mime/packages/")
        set(TIC80_PIXMAPS_DIR       "share/icons/hicolor/256x256/apps")
        set(TIC80_MIMETYPE_ICON_DIR "share/icons/hicolor/256x256/mimetypes")

        install(FILES ${PROJECT_SOURCE_DIR}/build/linux/ticotico.desktop DESTINATION ${TIC80_DESKTOP_DIR})
        install(FILES ${PROJECT_SOURCE_DIR}/build/linux/ticotico.xml DESTINATION ${TIC80_MIME_DIR})
        install(FILES ${PROJECT_SOURCE_DIR}/build/linux/ticotico.png DESTINATION ${TIC80_PIXMAPS_DIR})
        install(FILES ${PROJECT_SOURCE_DIR}/build/linux/ticotico.png DESTINATION ${TIC80_MIMETYPE_ICON_DIR} RENAME application-x-ticotico-cart.png)

    endif()

    install(CODE "set(CMAKE_INSTALL_LOCAL_ONLY true)")
    include(CPack)
endif()
