// SPDX-FileCopyrightText: 2025 Devin Lin <devin@kde.org>
// SPDX-FileCopyrightText: 2026 masterxq
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

pragma Singleton

import QtQuick

import org.kde.kirigami as Kirigami

QtObject {
    readonly property string fontFamily: Kirigami.Theme.defaultFont.family

    readonly property color keyboardBackgroundColor: Kirigami.Theme.backgroundColor
    readonly property color keyColor: Qt.lighter(keyboardBackgroundColor, 1.3)
    readonly property color specialKeyColor: Qt.lighter(keyboardBackgroundColor, 1.12)
    readonly property color keyPressedColor: Qt.darker(keyboardBackgroundColor, 1.3)
    readonly property color textColor: Kirigami.Theme.textColor
    readonly property color hintColor: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.textColor, keyColor, 0.5)
    readonly property color accentColor: Kirigami.Theme.highlightColor
    readonly property color popupColor: Kirigami.Theme.backgroundColor
    readonly property color popupBorderColor: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.textColor, Kirigami.Theme.backgroundColor, 0.9)
    readonly property color separatorColor: popupBorderColor
    readonly property color negativeColor: Kirigami.Theme.negativeTextColor

    readonly property real radius: Kirigami.Units.cornerRadius
    // Gap around each key inside its cell
    readonly property real keyMargin: 3
}
