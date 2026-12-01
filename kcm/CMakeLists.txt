# SPDX-FileCopyrightText: 2025 Devin Lin <devin@kde.org>
# SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

add_definitions(-DQT_NO_KEYWORDS)

kcmutils_add_qml_kcm(kcm_moblixkeyboard)

kconfig_add_kcfg_files(kcm_moblixkeyboard GENERATE_MOC ../src/moblixkeyboardsettings.kcfgc)

target_sources(kcm_moblixkeyboard PRIVATE
    plasmakeyboardkcm.cpp
    plasmakeyboardkcm.h
)

target_link_libraries(kcm_moblixkeyboard PRIVATE
    Qt::Core
    Qt::Qml
    KF6::CoreAddons
    KF6::I18n
    KF6::KCMUtilsQuick
    KF6::ConfigCore
    KF6::ConfigGui
)
