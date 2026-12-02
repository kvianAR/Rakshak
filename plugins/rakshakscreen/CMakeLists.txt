kdeconnect_add_plugin(kdeconnect_rakshakscreen SOURCES screenplugin.cpp capture.mm)
target_compile_options(kdeconnect_rakshakscreen PRIVATE "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
target_link_libraries(kdeconnect_rakshakscreen kdeconnectcore Qt::Core Qt::Gui KF6::I18n
    "-framework ScreenCaptureKit" "-framework AppKit" "-framework CoreGraphics" "-framework CoreMedia" "-framework CoreVideo")
