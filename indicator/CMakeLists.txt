add_definitions(-DTRANSLATION_DOMAIN=\"kdeconnect-indicator\")

qt_add_resources(kdeconnect_custom_icons_SRCS ${CMAKE_SOURCE_DIR}/icons/custom_icons.qrc)

set(indicator_SRCS
    main.cpp
    deviceindicator.cpp
    ${kdeconnect_custom_icons_SRCS}
    ${CMAKE_CURRENT_SOURCE_DIR}/systray_actions/battery_action.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/systray_actions/connectivity_action.cpp
)

if(NOT APPLE)
    include(ECMAddAppIcon)
    ecm_add_app_icon(indicator_SRCS ICONS
        ${CMAKE_SOURCE_DIR}/icons/app/sc-apps-kdeconnect.svg
        ${CMAKE_SOURCE_DIR}/icons/windows/32-apps-kdeconnect.png
        ${CMAKE_SOURCE_DIR}/icons/windows/48-apps-kdeconnect.png
        ${CMAKE_SOURCE_DIR}/icons/windows/64-apps-kdeconnect.png
        ${CMAKE_SOURCE_DIR}/icons/windows/128-apps-kdeconnect.png
        ${CMAKE_SOURCE_DIR}/icons/windows/256-apps-kdeconnect.png
        ${CMAKE_SOURCE_DIR}/icons/windows/512-apps-kdeconnect.png
    )

endif()

if (WIN32)
    list(APPEND indicator_SRCS indicatorhelper_win.cpp)
elseif (APPLE)
    list(APPEND indicator_SRCS indicatorhelper_mac.cpp serviceregister_mac.mm)
else ()
    list(APPEND indicator_SRCS indicatorhelper.cpp)
endif()

add_executable(kdeconnect-indicator MACOSX_BUNDLE ${indicator_SRCS})

ecm_qt_declare_logging_category(kdeconnect-indicator
    HEADER indicator_debug.h
    IDENTIFIER KDECONNECT_INDICATOR CATEGORY_NAME kdeconnect.indicator
    EXPORT kdeconnect-kde DESCRIPTION "kdeconnect (indicator)")


target_include_directories(kdeconnect-indicator PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/systray_actions)

target_link_libraries(kdeconnect-indicator Qt::Widgets Qt::QuickControls2 KF6::CoreAddons KF6::I18n KF6::Notifications KF6::DBusAddons KF6::ColorScheme KF6::Crash kdeconnectdbusinterfaces kdeconnectmodels kdeconnectcore kdeconnectversion)

if (WIN32)
    target_link_libraries(kdeconnect-indicator windowsapp)
else()
    target_link_libraries(kdeconnect-indicator KF6::StatusNotifierItem)
endif()

if (APPLE)
install(FILES org.kde.kdeconnect.rakshak-recovery.plist DESTINATION "Applications/KDE/KDE Connect.app/Contents/Library/LaunchAgents")
target_compile_definitions(kdeconnect-indicator PRIVATE RAKSHAK_DISPLAY_VERSION="${RAKSHAK_VERSION}v")
# Apple frameworks
target_link_libraries(kdeconnect-indicator "-framework AppKit" "-framework ServiceManagement")
# Apple app package
set_target_properties(kdeconnect-indicator PROPERTIES
    OUTPUT_NAME "KDE Connect"
    MACOSX_BUNDLE_BUNDLE_NAME "Rakshak"
    MACOSX_BUNDLE_ICON_FILE "Rakshak.icns"
    MACOSX_BUNDLE_LONG_VERSION_STRING "${RAKSHAK_VERSION}v"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${RAKSHAK_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${RAKSHAK_VERSION}"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.kde.kdeconnect"
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist
)
target_sources(kdeconnect-indicator PRIVATE ${CMAKE_SOURCE_DIR}/icons/macos/Rakshak.icns)
set_source_files_properties(${CMAKE_SOURCE_DIR}/icons/macos/Rakshak.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
qt_add_resources(kdeconnect-indicator "rakshak_tray"
    PREFIX "/rakshak"
    BASE "${CMAKE_SOURCE_DIR}/icons/macos"
    FILES "${CMAKE_SOURCE_DIR}/icons/macos/RakshakTemplate.png"
)
endif()

install(TARGETS kdeconnect-indicator ${KDECONNECT_INSTALL_TARGETS_DEFAULT_ARGS_BUNDLE})
install(PROGRAMS org.kde.kdeconnect.nonplasma.desktop DESTINATION ${KDE_INSTALL_APPDIR})
