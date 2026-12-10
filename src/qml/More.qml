/*
    SPDX-FileCopyrightText: 2026 masterxq

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2

import org.kde.kirigami as Kirigami

import io.github.masterxq.keyloom

// The "more" level in place of the keys: an overview and the pages edit, clipboard and settings. It stays
// open after actions; the strip leads back. On the lock screen only the language can be changed.
Item {
    id: more

    required property Keyloom keyloom
    readonly property KeyboardEngine engine: keyloom.engine
    readonly property Assist assist: keyloom.assist
    readonly property FieldSession session: keyloom.session
    readonly property Clipboard clipboard: keyloom.clipboard
    readonly property bool locked: clipboard.locked

    onVisibleChanged: {
        if (visible && engine.view === "clipboard") {
            clipboard.refreshHistory();
        }
    }
    Connections {
        target: more.engine
        function onViewChanged() {
            if (more.engine.view === "clipboard") {
                more.clipboard.refreshHistory();
            }
        }
    }

    component Tile: QQC2.AbstractButton {
        id: tile
        property string iconName
        property string subtitle
        focusPolicy: Qt.NoFocus
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentItem: ColumnLayout {
            spacing: 2
            Item {
                Layout.fillHeight: true
            }
            Kirigami.Icon {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Math.round(Math.min(tile.height * 0.35, Kirigami.Units.iconSizes.medium))
                Layout.preferredHeight: Layout.preferredWidth
                source: tile.iconName
                color: Theme.textColor
                isMask: true
            }
            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                color: Theme.textColor
                text: tile.text
            }
            QQC2.Label {
                visible: tile.subtitle !== ""
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                font.pixelSize: Math.round(Kirigami.Theme.smallFont.pixelSize)
                color: Theme.hintColor
                text: tile.subtitle
            }
            Item {
                Layout.fillHeight: true
            }
        }
        background: Rectangle {
            anchors.fill: parent
            anchors.margins: Theme.keyMargin
            radius: Theme.radius
            color: tile.pressed ? Theme.keyPressedColor : Theme.keyColor
        }
        onPressed: more.keyloom.feedback.keyDown()
    }

    component Toggle: QQC2.Switch {
        Layout.fillWidth: true
        focusPolicy: Qt.NoFocus
    }

    component EditButton: QQC2.AbstractButton {
        id: action
        property string iconName
        focusPolicy: Qt.NoFocus
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 1
        Layout.preferredHeight: 1
        opacity: enabled ? 1 : 0.35
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Item {
                Layout.fillWidth: true
            }
            Kirigami.Icon {
                visible: action.iconName !== ""
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Layout.preferredWidth
                source: action.iconName
                color: Theme.textColor
                isMask: true
            }
            QQC2.Label {
                visible: action.text !== ""
                color: Theme.textColor
                elide: Text.ElideRight
                text: action.text
            }
            Item {
                Layout.fillWidth: true
            }
        }
        background: Rectangle {
            anchors.fill: parent
            anchors.margins: Theme.keyMargin
            radius: Theme.radius
            color: action.pressed ? Theme.keyPressedColor : Theme.keyColor
        }
        onPressed: more.keyloom.feedback.keyDown()
    }

    // Overview
    GridLayout {
        anchors.fill: parent
        visible: more.engine.view === "more"
        columns: more.locked ? 1 : 3
        rowSpacing: 0
        columnSpacing: 0

        Tile {
            objectName: "kl_seite_bearbeiten"
            visible: !more.locked
            text: i18nc("@action:button keyboard page", "Edit")
            iconName: "edit-select-text"
            onClicked: more.engine.view = "edit"
        }
        Tile {
            objectName: "kl_seite_zwischenablage"
            visible: !more.locked
            text: i18nc("@action:button keyboard page", "Clipboard")
            iconName: "edit-paste"
            onClicked: more.engine.view = "clipboard"
        }
        Tile {
            objectName: "kl_sprache"
            text: more.engine.languageName
            subtitle: more.assist.missingInfo !== "" ? more.assist.missingInfo
                    : (more.engine.enabledLanguages.length > 1 ? i18nc("@info", "Tap to switch") : "")
            iconName: "globe"
            onClicked: more.engine.nextLanguage()
        }
        Tile {
            objectName: "kl_seite_einstellungen"
            visible: !more.locked
            text: i18nc("@action:button keyboard page", "Settings")
            iconName: "settings-configure"
            onClicked: more.engine.view = "settings"
        }
        Tile {
            objectName: "kl_ausblenden"
            visible: !more.locked
            text: i18nc("@action:button", "Hide keyboard")
            iconName: "input-keyboard-virtual-hide"
            onClicked: more.keyloom.hide()
        }
    }

    // Edit: keys of equal size in fixed places; what the field does not allow is greyed out
    GridLayout {
        anchors.fill: parent
        visible: more.engine.view === "edit" && !more.locked
        columns: 4
        rows: 3
        rowSpacing: 0
        columnSpacing: 0
        uniformCellWidths: true
        uniformCellHeights: true

        EditButton {
            objectName: "kl_b_ausschneiden"
            enabled: more.session.canCopy
            text: i18nc("@action:button", "Cut")
            iconName: "edit-cut"
            onClicked: more.assist.cut()
        }
        EditButton {
            objectName: "kl_b_kopieren"
            enabled: more.session.canCopy
            text: i18nc("@action:button", "Copy")
            iconName: "edit-copy"
            onClicked: more.assist.copy()
        }
        EditButton {
            objectName: "kl_b_einfuegen"
            enabled: more.clipboard.hasText
            text: i18nc("@action:button", "Paste")
            iconName: "edit-paste"
            onClicked: more.assist.paste()
        }
        EditButton {
            objectName: "kl_b_alles"
            enabled: more.session.shortcuts
            text: i18nc("@action:button", "Select all")
            iconName: "edit-select-all"
            onClicked: more.assist.shortcut("selectAll")
        }
        EditButton {
            objectName: "kl_b_pos1"
            iconName: "go-first-symbolic"
            onClicked: more.assist.editKey("home")
        }
        EditButton {
            objectName: "kl_b_links"
            iconName: "go-previous-symbolic"
            autoRepeat: true
            onClicked: more.assist.editKey("left")
        }
        EditButton {
            objectName: "kl_b_rechts"
            iconName: "go-next-symbolic"
            autoRepeat: true
            onClicked: more.assist.editKey("right")
        }
        EditButton {
            objectName: "kl_b_ende"
            iconName: "go-last-symbolic"
            onClicked: more.assist.editKey("end")
        }
        EditButton {
            objectName: "kl_b_rueckgaengig"
            enabled: more.session.shortcuts
            text: i18nc("@action:button", "Undo")
            iconName: "edit-undo"
            onClicked: more.assist.shortcut("undo")
        }
        EditButton {
            objectName: "kl_b_wiederholen"
            enabled: more.session.shortcuts
            text: i18nc("@action:button", "Redo")
            iconName: "edit-redo"
            onClicked: more.assist.shortcut("redo")
        }
    }

    // Clipboard history: a tap inserts, a long press only puts the entry into the clipboard
    ColumnLayout {
        objectName: "kl_seite_verlauf"
        anchors.fill: parent
        visible: more.engine.view === "clipboard" && !more.locked
        spacing: 0

        QQC2.Label {
            objectName: "kl_verlauf_leer"
            visible: more.clipboard.history.length === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
            color: Theme.hintColor
            text: more.clipboard.historyAvailable ? i18nc("@info", "The clipboard history is empty") : i18nc("@info", "No clipboard history")
        }
        Repeater {
            objectName: "kl_verlauf_liste"
            model: more.clipboard.history
            delegate: QQC2.AbstractButton {
                id: entry
                required property string modelData
                required property int index
                objectName: "kl_verlauf" + index
                Layout.fillWidth: true
                Layout.preferredHeight: more.height / 5
                focusPolicy: Qt.NoFocus
                contentItem: QQC2.Label {
                    leftPadding: Kirigami.Units.largeSpacing
                    rightPadding: Kirigami.Units.largeSpacing
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    color: Theme.textColor
                    text: entry.modelData.replace(/\s+/g, " ")
                }
                background: Rectangle {
                    anchors.fill: parent
                    anchors.margins: 1
                    radius: Theme.radius
                    color: entry.pressed ? Theme.keyPressedColor : Theme.keyColor
                }
                onPressed: more.keyloom.feedback.keyDown()
                onClicked: more.assist.insertText(modelData)
                onPressAndHold: more.assist.setClipboard(modelData)
            }
        }
        Item {
            visible: more.clipboard.history.length > 0
            Layout.fillHeight: true
        }
    }

    // Settings
    GridLayout {
        anchors.fill: parent
        visible: more.engine.view === "settings" && !more.locked
        columns: 2
        rowSpacing: 0
        columnSpacing: Kirigami.Units.smallSpacing

        Toggle {
            objectName: "kl_e_vorschlaege"
            text: i18nc("@option:check", "Suggestions")
            checked: KeyloomSettings.suggestionsEnabled
            onToggled: {
                KeyloomSettings.suggestionsEnabled = checked;
                KeyloomSettings.save();
            }
        }
        Toggle {
            objectName: "kl_e_lernen"
            text: i18nc("@option:check", "Learn words")
            checked: KeyloomSettings.learningEnabled
            onToggled: {
                KeyloomSettings.learningEnabled = checked;
                KeyloomSettings.save();
            }
        }
        Toggle {
            objectName: "kl_e_autokorrektur"
            text: i18nc("@option:check", "Correct typing errors")
            checked: KeyloomSettings.autoCorrectEnabled
            onToggled: {
                KeyloomSettings.autoCorrectEnabled = checked;
                KeyloomSettings.save();
            }
        }
        Toggle {
            objectName: "kl_e_mikrofon"
            text: i18nc("@option:check", "Microphone in the strip")
            checked: KeyloomSettings.microphoneInStrip
            onToggled: {
                KeyloomSettings.microphoneInStrip = checked;
                KeyloomSettings.save();
            }
        }
        Toggle {
            objectName: "kl_e_ton"
            text: i18nc("@option:check", "Sound")
            checked: KeyloomSettings.soundEnabled
            onToggled: {
                KeyloomSettings.soundEnabled = checked;
                KeyloomSettings.save();
            }
        }
        Toggle {
            objectName: "kl_e_vibration"
            text: i18nc("@option:check", "Vibration")
            checked: KeyloomSettings.vibrationEnabled
            onToggled: {
                KeyloomSettings.vibrationEnabled = checked;
                KeyloomSettings.save();
            }
        }
        EditButton {
            objectName: "kl_e_vergessen"
            text: i18nc("@action:button", "Delete learned words")
            iconName: "edit-clear-history"
            onPressAndHold: more.assist.clearLearned()
            onClicked: more.assist.showToast(i18nc("@info", "Press and hold to delete"))
        }
        EditButton {
            objectName: "kl_e_weitere"
            text: i18nc("@action:button", "More settings")
            iconName: "settings-configure"
            onClicked: more.keyloom.showSettings()
        }
    }
}
