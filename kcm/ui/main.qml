/*
    SPDX-FileCopyrightText: 2025 Devin Lin <devin@kde.org>
    SPDX-FileCopyrightText: 2026 masterxq

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2

import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM

KCM.SimpleKCM {
    id: root

    Kirigami.FormLayout {
        Repeater {
            model: kcm.languages
            delegate: QQC2.CheckBox {
                required property var modelData
                required property int index
                Kirigami.FormData.label: index === 0 ? i18n("Languages:") : ""
                text: modelData.name
                checked: modelData.enabled
                onToggled: kcm.setLanguageEnabled(modelData.code, checked)
            }
        }

        QQC2.CheckBox {
            Kirigami.FormData.label: i18n("Text:")
            text: i18n("Word suggestions")
            checked: kcm.settings.suggestionsEnabled
            onToggled: kcm.settings.suggestionsEnabled = checked
        }
        QQC2.CheckBox {
            text: i18n("Learn words")
            checked: kcm.settings.learningEnabled
            onToggled: kcm.settings.learningEnabled = checked
        }
        QQC2.CheckBox {
            text: i18n("Correct clear typing errors")
            checked: kcm.settings.autoCorrectEnabled
            onToggled: kcm.settings.autoCorrectEnabled = checked
        }
        QQC2.CheckBox {
            text: i18n("Capital letter at the start of a sentence")
            checked: kcm.settings.autoCapitalizationEnabled
            onToggled: kcm.settings.autoCapitalizationEnabled = checked
        }
        QQC2.CheckBox {
            text: i18n("Microphone in the suggestion strip")
            checked: kcm.settings.microphoneInStrip
            onToggled: kcm.settings.microphoneInStrip = checked
        }

        QQC2.CheckBox {
            Kirigami.FormData.label: i18n("Key press feedback:")
            text: i18n("Sound")
            checked: kcm.settings.soundEnabled
            onToggled: kcm.settings.soundEnabled = checked
        }
        QQC2.CheckBox {
            text: i18n("Vibration")
            checked: kcm.settings.vibrationEnabled
            onToggled: kcm.settings.vibrationEnabled = checked
        }
    }
}
