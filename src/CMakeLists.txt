# SPDX-FileCopyrightText: 2024 Aleix Pol <aleixpol@kde.org>
# SPDX-FileCopyrightText: 2025 Devin Lin <devin@kde.org>
# SPDX-FileCopyrightText: 2025 Kristen McWilliam <kristen@kde.org>
#
# SPDX-License-Identifier: BSD-2-Clause

configure_file(config-moblix-keyboard.h.cmake ${CMAKE_CURRENT_BINARY_DIR}/config-moblix-keyboard.h)

add_executable(moblix-keyboard)

ecm_add_qtwayland_client_protocol(moblix-keyboard PROTOCOL ${WaylandProtocols_DATADIR}/unstable/input-method/input-method-unstable-v1.xml BASENAME input-method-unstable-v1)
ecm_add_qtwayland_client_protocol(moblix-keyboard PROTOCOL ${WaylandProtocols_DATADIR}/unstable/text-input/text-input-unstable-v1.xml BASENAME text-input-unstable-v1)
ecm_add_qtwayland_client_protocol(moblix-keyboard PROTOCOL "${Wayland_DATADIR}/wayland.xml" BASENAME wayland)

target_sources(moblix-keyboard PRIVATE
    main.cpp
    inputpanelintegration.cpp
    inputpanelintegration.h
    inputpanelrole.h
    inputlisteneritem.cpp
    inputlisteneritem.h
    inputmethod.cpp
    inputmethod_p.h
    inputpanelwindow.cpp
    inputpanelwindow.h
    inputplugin.cpp
    inputplugin.h
    qwaylandinputpanelshellintegration.cpp
    qwaylandinputpanelshellintegration_p.h
    qwaylandinputpanelsurface.cpp
    qwaylandinputpanelsurface_p.h
    overlay/overlaycontroller.cpp
    overlay/overlaycontroller.h
    overlay/candidatemodel.cpp
    overlay/candidatemodel.h
    overlay/overlaytrigger.cpp
    overlay/overlaytrigger.h
    overlay/longpresstrigger.cpp
    overlay/longpresstrigger.h
    overlay/diacriticsdataloader.cpp
    overlay/diacriticsdataloader.h
    overlay/diacritics.qrc
    overlay/prefixquerytrigger.cpp
    overlay/prefixquerytrigger.h
    overlay/textexpansiontrigger.cpp
    overlay/textexpansiontrigger.h
    keyboardassist.cpp
    keyboardassist.h
    prediction/ngrammodel.cpp
    prediction/ngrammodel.h
    prediction/predictor.cpp
    prediction/predictor.h
    speech/melfeatures.cpp
    speech/melfeatures.h
    speech/numbers.cpp
    speech/numbers.h
    speech/transducer.cpp
    speech/transducer.h
    speech/speechcontroller.cpp
    speech/speechcontroller.h
)

if(PLASMA_KEYBOARD_VIBRATION_ENABLED)
    set_source_files_properties(dbus/org.sigxcpu.Feedback.Haptic.xml PROPERTIES INCLUDE vibrationevent.h)
    qt_add_dbus_interfaces(dbusinterface_SRCS
        dbus/org.sigxcpu.Feedback.Haptic.xml)

    target_sources(moblix-keyboard PRIVATE
        vibration.cpp
        vibration.h
        vibrationevent.h
        ${dbusinterface_SRCS}
    )
endif()

if(PLASMA_KEYBOARD_SOUND_ENABLED)
    target_sources(moblix-keyboard PRIVATE
        soundresources.qrc
    )
endif()

# ONNX Runtime reports errors through C++ exceptions
kde_source_files_enable_exceptions(speech/transducer.cpp)

ecm_qt_declare_logging_category(moblix-keyboard
    HEADER logging.h
    IDENTIFIER "PlasmaKeyboard"
    CATEGORY_NAME "org.codeberg.moblix.keyboard"
    DESCRIPTION "Moblix Keyboard"
    DEFAULT_SEVERITY Warning
)

ecm_add_qml_module(moblix-keyboard
    URI "org.codeberg.moblix.keyboard"
    GENERATE_PLUGIN_SOURCE
    DEPENDENCIES
    QtQuick
)

ecm_target_qml_sources(moblix-keyboard SOURCES
    qml/main.qml
    qml/LanguagePopup.qml
    qml/LanguagePopupDelegate.qml
    qml/DiacriticsOverlay.qml
    qml/OverlayWindow.qml
    qml/SuggestionStrip.qml
)
ecm_finalize_qml_module(moblix-keyboard)

kconfig_add_kcfg_files(moblix-keyboard GENERATE_MOC moblixkeyboardsettings.kcfgc)

target_include_directories(moblix-keyboard PRIVATE
    ${CMAKE_BINARY_DIR}
    # Add directories to include path for QML type registration
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/overlay
)

target_link_libraries(moblix-keyboard
    PRIVATE
    KF6::CoreAddons
    KF6::I18n
    KF6::I18nQml
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::Crash
    KF6::GuiAddons
    onnxruntime::onnxruntime
    Qt::Multimedia
    PkgConfig::XKBCommon
    Plasma::PlasmaQuick
    Qt::DBus
    Qt::Gui
    Qt::GuiPrivate
    Qt::VirtualKeyboard
    Qt::WaylandClient
    Qt::WaylandClientPrivate
    Wayland::Client
)

install(TARGETS moblix-keyboard ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(PROGRAMS org.codeberg.moblix.keyboard.desktop DESTINATION ${KDE_INSTALL_APPDIR})

add_subdirectory(styles)
add_subdirectory(qmlplugin)

install(DIRECTORY layouts DESTINATION ${CMAKE_INSTALL_PREFIX}/share/moblix-keyboard)
install(DIRECTORY overlay/diacritics DESTINATION ${CMAKE_INSTALL_PREFIX}/share/moblix-keyboard)

install(FILES moblixkeyboardsettings.kcfg DESTINATION ${KDE_INSTALL_KCFGDIR})

install(
    FILES ${CMAKE_CURRENT_SOURCE_DIR}/org.codeberg.moblix.keyboard.metainfo.xml
    DESTINATION ${KDE_INSTALL_METAINFODIR}
)
