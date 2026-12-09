kdeconnect_add_plugin(kdeconnect_clipboard SOURCES clipboardplugin.cpp)
if(NOT APPLE)
    target_sources(kdeconnect_clipboard PRIVATE clipboardlistener.cpp)
endif()

target_link_libraries(kdeconnect_clipboard kdeconnectcore
    Qt::DBus
    KF6::GuiAddons
    ${kdeconnect_clipboard_WL_LINK_LIBS}
)


install(FILES "kdeconnect_clipboard_config.qml" DESTINATION ${KDE_INSTALL_DATADIR}/kdeconnect)
