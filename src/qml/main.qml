/*
    SPDX-FileCopyrightText: 2024 Aleix Pol i Gonzalez <aleixpol@kde.org>
    SPDX-FileCopyrightText: 2026 masterxq

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQuick.Window

import io.github.masterxq.keyloom

// The window covers the screen (sized in C++, see InputPanelWindow); only the panel at the bottom takes input.
InputPanelWindow {
    id: root

    required property Keyloom keyloom
    readonly property KeyboardEngine engine: keyloom.engine

    fillScreen: true
    color: "transparent"

    readonly property bool portrait: Screen.height > Screen.width
    // Panel: 30 % of the screen height, at least 150; the strip takes its share from the keys
    readonly property real panelHeight: Math.max(Screen.height * 0.3, 150)
    readonly property real stripHeight: portrait ? 36 : 28
    // Keys no wider than six times the panel height (landscape), centred
    readonly property real contentWidth: Math.min(width - 2 * Theme.keyMargin, 6 * panelHeight)

    interactiveRegion: Qt.rect(panel.x, panel.y, panel.width, panel.height)

    Rectangle {
        id: panel
        objectName: "kl_panel"
        width: root.width
        height: root.panelHeight
        y: root.height - height
        color: Theme.keyboardBackgroundColor

        Item {
            id: content
            width: root.contentWidth
            height: parent.height
            anchors.horizontalCenter: parent.horizontalCenter

            Strip {
                id: strip
                keyloom: root.keyloom
                width: parent.width
                height: root.stripHeight
            }

            Item {
                id: body
                anchors {
                    top: strip.bottom
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                    bottomMargin: Theme.keyMargin
                }

                KeyArea {
                    id: keyArea
                    objectName: "kl_tasten"
                    anchors.fill: parent
                    engine: root.engine
                    visible: root.engine.view === "keys"
                    onKeyDown: root.keyloom.feedback.keyDown()

                    Keys {
                        anchors.fill: parent
                        keyArea: keyArea
                        engine: root.engine
                    }
                }

                More {
                    anchors.fill: parent
                    keyloom: root.keyloom
                    visible: !keyArea.visible
                }

                Toast {
                    text: root.keyloom.assist.toast
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: parent.height * 0.08
                }
            }
        }
    }
}
