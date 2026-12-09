/*
    SPDX-FileCopyrightText: 2026 masterxq

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick

import org.kde.kirigami as Kirigami

import io.github.masterxq.keyloom

// Drawing of the keys of a KeyArea; the KeyArea handles all input.
Item {
    id: keys

    required property KeyArea keyArea
    required property KeyboardEngine engine

    // Key actions (keyboard::Action)
    readonly property int actionChar: 0
    readonly property int actionShift: 1
    readonly property int actionBackspace: 2
    readonly property int actionEnter: 3
    readonly property int actionSpace: 4

    // One set of keys per page, all kept; a page switch only changes which one is visible
    Repeater {
        model: keys.keyArea.pageModels

        delegate: Item {
            id: page
            required property var modelData
            required property int index
            anchors.fill: parent
            visible: index === keys.keyArea.page

            Repeater {
                model: page.modelData

                // Rows stay when the layout changes; only their data changes
                delegate: Item {
                    id: key
                    required property real keyX
                    required property real keyY
                    required property real keyWidth
                    required property real keyHeight
                    required property int action
                    required property string label
                    required property string hint
                    required property bool present
                    required property bool pressed
                    readonly property bool special: action !== keys.actionChar && action !== keys.actionSpace
                    readonly property string iconName: {
                        switch (action) {
                        case keys.actionShift:
                            return keys.engine.shiftState === KeyboardEngine.CapsLock ? "keyboard-caps-locked-symbolic"
                                 : keys.engine.shiftState !== KeyboardEngine.ShiftOff ? "keyboard-caps-enabled-symbolic"
                                 : "keyboard-caps-disabled-symbolic";
                        case keys.actionBackspace:
                            return "edit-clear-symbolic";
                        case keys.actionEnter:
                            return "keyboard-enter-symbolic";
                        default:
                            return "";
                        }
                    }

                    visible: present
                    x: keyX
                    y: keyY
                    width: keyWidth
                    height: keyHeight

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: Theme.keyMargin
                        radius: Theme.radius
                        color: key.pressed ? Theme.keyPressedColor
                             : (key.action === keys.actionShift && keys.engine.shiftState !== KeyboardEngine.ShiftOff) ? Qt.tint(Theme.keyColor, Qt.rgba(Theme.accentColor.r, Theme.accentColor.g, Theme.accentColor.b, 0.35))
                             : key.special ? Theme.specialKeyColor : Theme.keyColor

                        Text {
                            visible: key.iconName === "" && key.action !== keys.actionSpace && key.label !== ""
                            anchors.centerIn: parent
                            text: key.label
                            color: Theme.textColor
                            font.family: Theme.fontFamily
                            font.pixelSize: key.special ? Math.round(parent.height * 0.3) : Math.round(parent.height * 0.45)
                        }
                        Text {
                            visible: key.hint !== ""
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 2
                            text: key.hint
                            color: Theme.hintColor
                            font.family: Theme.fontFamily
                            font.pixelSize: Math.round(parent.height * 0.22)
                        }
                        Kirigami.Icon {
                            visible: key.iconName !== ""
                            anchors.centerIn: parent
                            width: Math.round(Math.min(parent.width, parent.height) * 0.5)
                            height: width
                            color: Theme.textColor
                            isMask: true
                            source: key.iconName
                        }
                        // Space bar: the language, and the cursor mode while sliding
                        Text {
                            visible: key.action === keys.actionSpace
                            anchors.centerIn: parent
                            text: keys.keyArea.cursorMode ? "◀ ▶" : keys.engine.languageName
                            color: Theme.hintColor
                            font.family: Theme.fontFamily
                            font.pixelSize: Math.round(parent.height * 0.25)
                        }
                    }
                }
            }
        }
    }

    // Preview of the pressed letter above its key
    Rectangle {
        readonly property rect keyRect: keys.keyArea.previewRect
        visible: keys.keyArea.previewKey >= 0 && keys.keyArea.popupKeys.length === 0
        x: keyRect.x + (keyRect.width - width) / 2
        y: keyRect.y - height + Theme.keyMargin
        width: Math.max(keyRect.width, keyRect.height * 0.8)
        height: keyRect.height
        radius: Theme.radius
        color: Theme.popupColor
        border.color: Theme.popupBorderColor
        z: 2
        Text {
            anchors.centerIn: parent
            text: keys.keyArea.previewLabel
            color: Theme.textColor
            font.family: Theme.fontFamily
            font.pixelSize: Math.round(parent.height * 0.5)
        }
    }

    // Alternatives of a long pressed key; sliding selects
    Rectangle {
        objectName: "kl_alternativen"
        visible: keys.keyArea.popupKeys.length > 0
        x: keys.keyArea.popupRect.x
        y: keys.keyArea.popupRect.y
        width: keys.keyArea.popupRect.width
        height: keys.keyArea.popupRect.height
        radius: Theme.radius
        color: Theme.popupColor
        border.color: Theme.popupBorderColor
        z: 3
        Row {
            anchors.fill: parent
            Repeater {
                model: keys.keyArea.popupKeys
                delegate: Rectangle {
                    required property string modelData
                    required property int index
                    width: keys.keyArea.popupRect.width / Math.max(1, keys.keyArea.popupKeys.length)
                    height: parent.height
                    radius: Theme.radius
                    color: index === keys.keyArea.popupIndex ? Theme.accentColor : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: parent.modelData
                        color: Theme.textColor
                        font.family: Theme.fontFamily
                        font.pixelSize: Math.round(parent.height * 0.45)
                    }
                }
            }
        }
    }
}
