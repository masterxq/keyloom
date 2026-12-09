/*
    SPDX-FileCopyrightText: 2026 masterxq

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import QtQuick.Controls as QQC2

import org.kde.kirigami as Kirigami

import io.github.masterxq.keyloom

// Strip above the keys. With the keys: cut and copy while text is selected, otherwise the copied text as a
// chip or three word suggestions (best in the middle), the dictation button and on the right the button to
// the "more" level. On the "more" level: back one step, the title and a button straight back to the keys.
Item {
    id: strip

    required property Keyloom keyloom
    readonly property Assist assist: keyloom.assist
    readonly property KeyboardEngine engine: keyloom.engine
    readonly property FieldSession session: keyloom.session
    readonly property bool keysView: engine.view === "keys"

    // SpeechController.State: Idle 0, Loading 1, Listening 2, Finishing 3, Error 4
    readonly property int speechState: assist.speech.state
    readonly property bool dictating: speechState === 1 || speechState === 2 || speechState === 3

    readonly property var suggestions: assist.suggestions
    // Display order: second best, best, third best
    readonly property var slots: suggestions.length >= 3 ? [1, 0, 2] : (suggestions.length === 2 ? [1, 0] : (suggestions.length === 1 ? [0] : []))

    // The button on the right is 7 mm wide, the strip is lower than that
    readonly property real mm: Screen.pixelDensity > 1 ? Screen.pixelDensity : 6
    readonly property real kebabWidth: Math.min(Math.max(7 * mm, height), 3 * height)

    component StripButton: QQC2.AbstractButton {
        id: button
        property string iconName
        property bool active: false
        Layout.fillHeight: true
        Layout.preferredWidth: strip.height * 1.25
        focusPolicy: Qt.NoFocus
        contentItem: Item {
            Kirigami.Icon {
                anchors.centerIn: parent
                width: Math.round(strip.height * 0.55)
                height: width
                source: button.iconName
                color: button.active ? Theme.negativeColor : Theme.textColor
                isMask: true
            }
        }
        background: Rectangle {
            radius: Theme.radius
            color: button.pressed ? Theme.keyPressedColor : "transparent"
        }
        onPressed: strip.keyloom.feedback.keyDown()
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // "More" level: back one step
        StripButton {
            objectName: "kl_zurueck"
            visible: !strip.keysView
            iconName: "go-previous-symbolic"
            onClicked: strip.engine.view = strip.engine.view === "more" ? "keys" : "more"
        }
        QQC2.Label {
            visible: !strip.keysView
            Layout.fillWidth: true
            Layout.fillHeight: true
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            color: Theme.textColor
            font.pixelSize: Math.round(strip.height * 0.42)
            text: {
                switch (strip.engine.view) {
                case "edit":
                    return i18nc("@title keyboard page", "Edit");
                case "clipboard":
                    return i18nc("@title keyboard page", "Clipboard");
                case "settings":
                    return i18nc("@title keyboard page", "Settings");
                default:
                    return i18nc("@title keyboard page", "More");
                }
            }
        }

        // Selection: cut and copy
        RowLayout {
            visible: strip.keysView && !strip.dictating && strip.session.canCopy
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            StripButton {
                objectName: "kl_ausschneiden"
                iconName: "edit-cut"
                onClicked: strip.assist.cut()
            }
            StripButton {
                objectName: "kl_kopieren"
                iconName: "edit-copy"
                onClicked: strip.assist.copy()
            }
            Item {
                Layout.fillWidth: true
            }
        }

        // Copied text
        QQC2.AbstractButton {
            id: chip
            objectName: "kl_chip"
            visible: strip.keysView && !strip.dictating && !strip.session.canCopy && strip.assist.chipVisible
            Layout.fillWidth: true
            Layout.fillHeight: true
            focusPolicy: Qt.NoFocus
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Icon {
                    Layout.preferredWidth: Math.round(strip.height * 0.5)
                    Layout.preferredHeight: Layout.preferredWidth
                    source: "edit-paste"
                    color: Theme.textColor
                    isMask: true
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    color: Theme.textColor
                    font.pixelSize: Math.round(strip.height * 0.4)
                    text: strip.assist.chipTextless ? i18nc("@action:button paste from the clipboard", "Paste") : strip.assist.chipText.replace(/\s+/g, " ")
                }
            }
            background: Rectangle {
                anchors.fill: parent
                anchors.margins: 3
                radius: height / 2
                color: chip.pressed ? Theme.keyPressedColor : Theme.keyColor
            }
            onPressed: strip.keyloom.feedback.keyDown()
            onClicked: strip.assist.acceptChip()
        }

        // Suggestions
        Item {
            visible: strip.keysView && !strip.dictating && !strip.session.canCopy && !strip.assist.chipVisible && strip.speechState !== 4
            Layout.fillWidth: true
            Layout.fillHeight: true

            Row {
                anchors.fill: parent
                Repeater {
                    model: strip.slots
                    delegate: QQC2.AbstractButton {
                        id: cell
                        required property int modelData
                        required property int index
                        objectName: "kl_vorschlag" + modelData
                        width: parent.width / Math.max(1, strip.slots.length)
                        height: parent.height
                        focusPolicy: Qt.NoFocus
                        contentItem: QQC2.Label {
                            text: strip.suggestions[cell.modelData] ?? ""
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            font.family: Theme.fontFamily
                            font.pixelSize: Math.round(strip.height * 0.44)
                            font.bold: cell.modelData === 0 && strip.slots.length > 1
                            color: Theme.textColor
                        }
                        background: Rectangle {
                            radius: Theme.radius
                            color: cell.pressed ? Theme.keyPressedColor : "transparent"
                            Rectangle {
                                visible: cell.index > 0
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                width: 1
                                height: parent.height * 0.5
                                color: Theme.separatorColor
                            }
                        }
                        onPressed: strip.keyloom.feedback.keyDown()
                        onClicked: strip.assist.acceptSuggestion(cell.modelData)
                    }
                }
            }
        }

        QQC2.Label {
            visible: strip.keysView && strip.speechState === 4
            Layout.fillWidth: true
            Layout.fillHeight: true
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            font.pixelSize: Math.round(strip.height * 0.4)
            color: Theme.negativeColor
            text: i18nc("@info:status speech recognition", "Speech recognition is not available")
        }

        // Dictation
        RowLayout {
            visible: strip.keysView && strip.dictating
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Kirigami.Units.smallSpacing

            Item {
                Layout.preferredWidth: strip.height * 1.6
                Layout.fillHeight: true
                Row {
                    anchors.centerIn: parent
                    spacing: 2
                    Repeater {
                        model: 5
                        Rectangle {
                            required property int index
                            width: 3
                            radius: 1.5
                            anchors.verticalCenter: parent.verticalCenter
                            height: Math.max(3, strip.height * 0.6 * Math.min(1, strip.assist.speech.level * (1.6 - Math.abs(index - 2) * 0.3)))
                            color: Theme.negativeColor
                        }
                    }
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                font.pixelSize: Math.round(strip.height * 0.4)
                color: Theme.textColor
                text: strip.speechState === 1 ? i18nc("@info:status speech recognition", "Loading speech recognition…")
                    : strip.speechState === 3 ? i18nc("@info:status speech recognition", "Finishing…")
                    : i18nc("@info:status speech recognition", "Speak now")
            }
        }

        StripButton {
            objectName: "kl_mikrofon"
            visible: strip.keysView && (strip.assist.microphoneVisible || strip.dictating)
            iconName: strip.dictating ? "media-playback-stop" : "audio-input-microphone"
            active: strip.dictating
            onClicked: strip.assist.toggleSpeech()
        }

        // Kebab: the "more" level; there it leads straight back to the keys
        StripButton {
            objectName: strip.keysView ? "kl_mehr" : "kl_tastatur"
            Layout.preferredWidth: strip.kebabWidth
            iconName: strip.keysView ? "overflow-menu" : "input-keyboard-virtual"
            onClicked: strip.engine.view = strip.keysView ? "more" : "keys"
        }
    }
}
