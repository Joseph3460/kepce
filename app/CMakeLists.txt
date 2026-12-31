find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Widgets Qml Quick QuickControls2 Network DBus Svg)
set(CMAKE_AUTOMOC ON)

add_library(kepce-ui STATIC backend.cpp backend.h downloadmodel.cpp downloadmodel.h ipc.cpp ipc.h browsers.cpp browsers.h videojobs.cpp videojobs.h
            activity.cpp activity.h phoneshare.cpp phoneshare.h playlist.cpp playlist.h history.cpp history.h filechecker.cpp filechecker.h watchserver.cpp watchserver.h childprocess.cpp childprocess.h theme.cpp theme.h toolupdater.cpp toolupdater.h)
target_include_directories(kepce-ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepce-ui PUBLIC kepce-core Qt6::Core Qt6::Gui Qt6::DBus Qt6::Network)
if(WIN32)
  find_package(KF6IconThemes REQUIRED)
  target_link_libraries(kepce-ui PRIVATE KF6::IconThemes)
endif()

add_executable(kepce-host host.cpp)
target_link_libraries(kepce-host PRIVATE kepce-ui)

qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)
set(KEPCE_QML qml/Main.qml qml/Sidebar.qml qml/DownloadDelegate.qml qml/AddDialog.qml qml/RefreshDialog.qml
    qml/ProgressLine.qml qml/RemoveDialog.qml qml/SettingsDialog.qml
    qml/TimePicker.qml qml/ScheduleDialog.qml qml/RenameDialog.qml qml/HoursDialog.qml qml/PhoneDialog.qml qml/QrCode.qml qml/PlaylistDialog.qml qml/SummaryDialog.qml qml/RulesDialog.qml qml/CheckDialog.qml qml/ShutdownDialog.qml)
foreach(file ${KEPCE_QML})
  get_filename_component(name ${file} NAME)
  set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()

add_executable(kepce WIN32 main.cpp)
if(WIN32)
  enable_language(RC)
  target_sources(kepce PRIVATE kepce.rc)
endif()
qt_add_qml_module(kepce URI Kepce VERSION 1.0 QML_FILES ${KEPCE_QML})
qt_add_resources(kepce kepce_icon PREFIX "/" FILES kepce.svg)
target_link_libraries(kepce PRIVATE kepce-ui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Network Qt6::Svg)
target_compile_definitions(kepce PRIVATE KEPCE_VERSION="${PROJECT_VERSION}")

include(GNUInstallDirs)
install(TARGETS kepce kepce-host)
add_custom_target(kepce-eklenti ALL COMMAND sh ${PROJECT_SOURCE_DIR}/extension/paketle.sh VERBATIM)
install(FILES ${PROJECT_SOURCE_DIR}/extension/dist/kepce-firefox.xpi DESTINATION ${CMAKE_INSTALL_DATADIR}/kepce/eklenti)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/extension/dist/chrome DESTINATION ${CMAKE_INSTALL_DATADIR}/kepce/eklenti)
install(FILES io.github.joseph3460.Kepce.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES kepce.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
        RENAME io.github.joseph3460.Kepce.svg)

# Kullanıcı klasörüne kurulumda eski simge önbelleği yeni simgeyi gizler; paketlerde bunu pacman yapar.
install(CODE [[
  if(NOT DEFINED ENV{DESTDIR})
    set(theme "${CMAKE_INSTALL_PREFIX}/share/icons/hicolor")
    find_program(UPDATE_ICONS NAMES gtk-update-icon-cache gtk4-update-icon-cache)
    if(UPDATE_ICONS AND EXISTS "${theme}/icon-theme.cache")
      execute_process(COMMAND ${UPDATE_ICONS} --force --ignore-theme-index --quiet "${theme}")
    endif()
    file(TOUCH_NOCREATE "${theme}")
    find_program(BUILD_SYCOCA kbuildsycoca6)
    if(BUILD_SYCOCA)
      execute_process(COMMAND ${BUILD_SYCOCA} OUTPUT_QUIET ERROR_QUIET)
    endif()
  endif()
]])
