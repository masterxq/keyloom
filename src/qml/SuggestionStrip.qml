/*
    SPDX-FileCopyrightText: 2026 masterxq

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2

import org.kde.kirigami as Kirigami

import org.codeberg.moblix.keyboard
import org.codeberg.moblix.keyboard.lib as PlasmaKeyboard

// Strip above the keys: clipboard actions on the left, three word suggestions (best in the middle),
// dictation on the right. While dictating, the suggestions give way to the state of the recogniser.
// An info button appears when the active language lacks a model; it opens infoOpen.
Item {
    id: strip

    property KeyboardAssist assist
    readonly property var speech: assist ? assist.speech : null
    // SpeechController.State: Idle 0, Loading 1, Listening 2, Finishing 3, Error 4
    readonly property int speechState: speech ? speech.state : 0
    readonly property bool dictating: speechState === 1 || speechState === 2 || speechState === 3

    readonly property var suggestions: assist ? assist.suggestions : []
    // Display order: second best, best, third best
    readonly property var slots: suggestions.length >= 3 ? [1, 0, 2] : (suggestions.length === 2 ? [1, 0] : (suggestions.length === 1 ? [0] : []))

    // The explanation of missing models is shown (by the panel, over the keys)
    property bool infoOpen: false
    readonly property string missingInfo: assist ? assist.missingInfo : ""
    onMissingInfoChanged: {
        if (missingInfo === "") {
            infoOpen = false;
        }
    }

    signal feedback()

    implicitHeight: PlasmaKeyboard.BreezeConstants.stripHeight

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
                color: button.active ? Kirigami.Theme.negativeTextColor : PlasmaKeyboard.BreezeConstants.keyTextColor
                isMask: true
            }
        }
        background: Rectangle {
            radius: PlasmaKeyboard.BreezeConstants.buttonRadius
            color: button.pressed ? PlasmaKeyboard.BreezeConstants.normalKeyPressedBackgroundColor
                   : (button.active ? Qt.rgba(Kirigami.Theme.negativeTextColor.r, Kirigami.Theme.negativeTextColor.g, Kirigami.Theme.negativeTextColor.b, 0.15) : "transparent")
        }
        onPressed: strip.feedback()
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Kirigami.Units.smallSpacing
        anchors.rightMargin: Kirigami.Units.smallSpacing
        spacing: 0

        StripButton {
            iconName: "edit-cut"
            visible: strip.assist && strip.assist.hasSelection && !strip.dictating
            onClicked: strip.assist.cut()
        }
        StripButton {
            iconName: "edit-copy"
            visible: strip.assist && strip.assist.hasSelection && !strip.dictating
            onClicked: strip.assist.copy()
        }
        StripButton {
            iconName: "edit-paste"
            visible: strip.assist && strip.assist.canPaste && !strip.dictating
            onClicked: strip.assist.paste()
        }

        QQC2.Label {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: strip.speechState === 4
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            font.pixelSize: Math.round(strip.height * 0.4)
            color: Kirigami.Theme.negativeTextColor
            text: i18nc("@info:status speech recognition", "Speech recognition is not available")
        }

        // Suggestions
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !strip.dictating && strip.speechState !== 4

            Row {
                anchors.fill: parent
                Repeater {
                    model: strip.slots
                    delegate: QQC2.AbstractButton {
                        id: cell
                        required property int modelData
                        required property int index
                        width: parent.width / Math.max(1, strip.slots.length)
                        height: parent.height
                        focusPolicy: Qt.NoFocus
                        contentItem: QQC2.Label {
                            text: strip.suggestions[cell.modelData] ?? ""
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            font.family: PlasmaKeyboard.BreezeConstants.fontFamily
                            font.pixelSize: Math.round(strip.height * 0.44)
                            font.bold: cell.modelData === 0 && strip.slots.length > 1
                            color: PlasmaKeyboard.BreezeConstants.keyTextColor
                        }
                        background: Rectangle {
                            radius: PlasmaKeyboard.BreezeConstants.buttonRadius
                            color: cell.pressed ? PlasmaKeyboard.BreezeConstants.normalKeyPressedBackgroundColor : "transparent"
                            Rectangle {
                                visible: cell.index > 0
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                width: 1
                                height: parent.height * 0.5
                                color: PlasmaKeyboard.BreezeConstants.popupBorderColor
                            }
                        }
                        onPressed: strip.feedback()
                        onClicked: strip.assist.acceptSuggestion(cell.modelData)
                    }
                }
            }
        }

        // Dictation state
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: strip.dictating
            spacing: Kirigami.Units.smallSpacing

            Item {
                Layout.preferredWidth: strip.height * 1.6
                Layout.fillHeight: true
                // Input level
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
                            height: Math.max(3, strip.height * 0.6 * Math.min(1, (strip.speech ? strip.speech.level : 0) * (1.6 - Math.abs(index - 2) * 0.3)))
                            color: Kirigami.Theme.negativeTextColor
                            Behavior on height {
                                NumberAnimation {
                                    duration: 80
                                }
                            }
                        }
                    }
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                font.pixelSize: Math.round(strip.height * 0.4)
                color: PlasmaKeyboard.BreezeConstants.keyTextColor
                text: strip.speechState === 1 ? i18nc("@info:status speech recognition", "Loading speech recognition…")
                    : strip.speechState === 3 ? i18nc("@info:status speech recognition", "Finishing…")
                    : i18nc("@info:status speech recognition", "Speak now")
            }
        }

        StripButton {
            iconName: "dialog-information"
            active: strip.infoOpen
            visible: strip.missingInfo !== "" && !strip.dictating
            onClicked: strip.infoOpen = !strip.infoOpen
        }

        StripButton {
            iconName: strip.dictating ? "media-playback-stop" : "audio-input-microphone"
            active: strip.dictating
            visible: strip.assist && strip.assist.speechAvailable
            onClicked: strip.assist.toggleSpeech()
        }
    }
}
