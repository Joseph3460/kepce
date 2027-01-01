# cpack -G DEB veya RPM. Arch paketi PKGBUILD ile yapılır.
set(CPACK_PACKAGE_NAME kepce)
set(CPACK_PACKAGE_VENDOR "Joseph3460")
set(CPACK_PACKAGE_CONTACT "Joseph3460 <186700617+Joseph3460@users.noreply.github.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Kepçe indirme yöneticisi")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/Joseph3460/kepce")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_INSTALL_PREFIX /usr)
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_SET_DESTDIR ON)
set(CPACK_STRIP_FILES ON)

set(CPACK_DEBIAN_FILE_NAME "Kepce-${PROJECT_VERSION}-debian-ubuntu.deb")
set(CPACK_DEBIAN_PACKAGE_SECTION net)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
string(JOIN ", " CPACK_DEBIAN_PACKAGE_DEPENDS qt6-svg-plugins qml6-module-org-kde-kirigami qml6-module-org-kde-prison
       qml6-module-org-kde-desktop qml6-module-qtquick-controls qml6-module-qtquick-dialogs qml6-module-qtquick-layouts
       qml6-module-qtquick-window qml6-module-qtqml-workerscript)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "yt-dlp, ffmpeg, nodejs, libarchive-tools")

set(CPACK_RPM_FILE_NAME "Kepce-${PROJECT_VERSION}-fedora.rpm")
set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-or-later")
set(CPACK_RPM_PACKAGE_REQUIRES "kf6-kirigami, kf6-prison, kf6-qqc2-desktop-style, yt-dlp, /usr/bin/ffmpeg, /usr/bin/node, bsdtar")
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION /usr/share/applications /usr/share/icons /usr/share/icons/hicolor
    /usr/share/icons/hicolor/scalable /usr/share/icons/hicolor/scalable/apps)
include(CPack)
