# SPDX-FileCopyrightText: 2024 Aleix Pol <aleixpol@kde.org>
# SPDX-FileCopyrightText: 2025 Devin Lin <devin@kde.org>
# SPDX-FileCopyrightText: 2025 Kristen McWilliam <kristen@kde.org>
# SPDX-FileCopyrightText: 2026 masterxq
#
# SPDX-License-Identifier: BSD-2-Clause

configure_file(config-keyloom.h.cmake ${CMAKE_CURRENT_BINARY_DIR}/config-keyloom.h)

# Text mirror and field profile without Wayland and UI, also used by the autotests
add_library(keyloom_core STATIC
    core/textmirror.cpp
    core/textmirror.h
    core/fieldprofile.h
)
target_include_directories(keyloom_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(keyloom_core PUBLIC Qt::Core)
set_target_properties(keyloom_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(keyloom)

ecm_add_qtwayland_client_protocol(keyloom PROTOCOL ${WaylandProtocols_DATADIR}/unstable/input-method/input-method-unstable-v1.xml BASENAME input-method-unstable-v1)
ecm_add_qtwayland_client_protocol(keyloom PROTOCOL ${WaylandProtocols_DATADIR}/unstable/text-input/text-input-unstable-v1.xml BASENAME text-input-unstable-v1)
ecm_add_qtwayland_client_protocol(keyloom PROTOCOL "${Wayland_DATADIR}/wayland.xml" BASENAME wayland)

target_sources(keyloom PRIVATE
    main.cpp
    keyloom.cpp
    keyloom.h
    testport.cpp
    testport.h
    feedback.cpp
    feedback.h
    inputpanelintegration.cpp
    inputpanelintegration.h
    inputpanelrole.h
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
    core/fieldsession.cpp
    core/fieldsession.h
    core/shortcuts.cpp
    core/shortcuts.h
    keyboard/layout.cpp
    keyboard/layout.h
    keyboard/keyboardengine.cpp
    keyboard/keyboardengine.h
    keyboard/keyarea.cpp
    keyboard/keyarea.h
    assist/assist.cpp
    assist/assist.h
    assist/clipboard.cpp
    assist/clipboard.h
    prediction/ngrammodel.cpp
    prediction/ngrammodel.h
    prediction/predictor.cpp
    prediction/predictor.h
    speech/melfeatures.cpp
    speech/melfeatures.h
    speech/numbers.cpp
    speech/numbers_en.cpp
    speech/numbers.h
    speech/transducer.cpp
    speech/transducer.h
    speech/speechcontroller.cpp
    speech/speechcontroller.h
)

if(KEYLOOM_VIBRATION_ENABLED)
    set_source_files_properties(dbus/org.sigxcpu.Feedback.Haptic.xml PROPERTIES INCLUDE vibrationevent.h)
    qt_add_dbus_interfaces(dbusinterface_SRCS
        dbus/org.sigxcpu.Feedback.Haptic.xml)

    target_sources(keyloom PRIVATE
        vibration.cpp
        vibration.h
        vibrationevent.h
        ${dbusinterface_SRCS}
    )
endif()

if(KEYLOOM_SOUND_ENABLED)
    target_sources(keyloom PRIVATE
        soundresources.qrc
    )
endif()

# ONNX Runtime reports errors through C++ exceptions
kde_source_files_enable_exceptions(speech/transducer.cpp)

ecm_qt_declare_logging_category(keyloom
    HEADER logging.h
    IDENTIFIER "KEYLOOM"
    CATEGORY_NAME "io.github.masterxq.keyloom"
    DESCRIPTION "Keyloom"
    DEFAULT_SEVERITY Warning
)

ecm_add_qml_module(keyloom
    URI "io.github.masterxq.keyloom"
    GENERATE_PLUGIN_SOURCE
    DEPENDENCIES
    QtQuick
)

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
ecm_target_qml_sources(keyloom SOURCES
    qml/main.qml
    qml/Theme.qml
    qml/Keys.qml
    qml/Strip.qml
    qml/More.qml
    qml/Toast.qml
)
ecm_finalize_qml_module(keyloom)

kconfig_add_kcfg_files(keyloom GENERATE_MOC keyloomsettings.kcfgc)

# The QML type registration includes the headers by file name
target_include_directories(keyloom PRIVATE
    ${CMAKE_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/assist
    ${CMAKE_CURRENT_SOURCE_DIR}/core
    ${CMAKE_CURRENT_SOURCE_DIR}/keyboard
    ${CMAKE_CURRENT_SOURCE_DIR}/speech
)

target_link_libraries(keyloom
    PRIVATE
    keyloom_core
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
    Qt::DBus
    Qt::Gui
    Qt::GuiPrivate
    Qt::Network
    Qt::Quick
    Qt::WaylandClient
    Qt::WaylandClientPrivate
    Wayland::Client
)

install(TARGETS keyloom ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(PROGRAMS io.github.masterxq.keyloom.desktop DESTINATION ${KDE_INSTALL_APPDIR})

install(FILES keyloomsettings.kcfg DESTINATION ${KDE_INSTALL_KCFGDIR})

install(
    FILES ${CMAKE_CURRENT_SOURCE_DIR}/io.github.masterxq.keyloom.metainfo.xml
    DESTINATION ${KDE_INSTALL_METAINFODIR}
)
