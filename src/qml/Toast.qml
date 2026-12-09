/*
    SPDX-FileCopyrightText: 2026 masterxq

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick

import io.github.masterxq.keyloom

// Short notice for results that cannot be seen otherwise ("Copied"); the text clears itself.
Rectangle {
    id: toast
    property string text

    objectName: "kl_toast"
    visible: text !== ""
    width: label.implicitWidth + 24
    height: label.implicitHeight + 12
    radius: height / 2
    color: Qt.rgba(Theme.textColor.r, Theme.textColor.g, Theme.textColor.b, 0.85)
    z: 10

    Text {
        id: label
        anchors.centerIn: parent
        text: toast.text
        color: Theme.keyboardBackgroundColor
        font.family: Theme.fontFamily
    }
}
