/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include "fieldprofile.h"
#include "shortcuts.h"
#include "textmirror.h"

#include <QObject>
#include <QTimer>
#include <qqmlintegration.h>

class InputPlugin;

/**
 * The focused field as the keyboard sees it: the text mirror, the profile from the content type and the only
 * place that changes the text of the field (commit, delete, keys). Every change goes to the mirror at once.
 */
class FieldSession : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the keyboard")

    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool blind READ blind NOTIFY profileChanged)
    Q_PROPERTY(bool secret READ secret NOTIFY profileChanged)
    Q_PROPERTY(bool shortcuts READ shortcuts NOTIFY profileChanged)
    Q_PROPERTY(bool canCopy READ canCopy NOTIFY textChanged)

public:
    struct Counters {
        int activate = 0;
        int deactivate = 0;
        int reset = 0;
        int surrounding = 0;
        int commitState = 0;
        int repeatedEchoes = 0;
    };

    explicit FieldSession(InputPlugin *input, QObject *parent = nullptr);

    bool active() const;
    bool blind() const
    {
        return m_mirror.blind();
    }
    bool secret() const
    {
        return m_profile.secret;
    }
    bool shortcuts() const
    {
        return m_profile.shortcuts;
    }
    const core::FieldProfile &profile() const
    {
        return m_profile;
    }
    const core::TextMirror &mirror() const
    {
        return m_mirror;
    }
    const Counters &counters() const
    {
        return m_counters;
    }
    uint32_t contentHint() const;
    uint32_t contentPurpose() const;

    /// A selection that lies within the reported text of a field that reports its text
    bool canCopy() const;

    // Changes of the field text
    void commitText(const QString &text);
    /// Replaces @p before UTF-16 units before and @p after after the cursor with @p text
    void replaceAround(int before, int after, const QString &text);
    void sendKey(uint32_t keysym);
    /// Sends a key combination; only where profile().shortcuts allows it
    bool sendShortcut(uint32_t keysym, bool ctrl, bool shift);
    /// Preview text (dictation); committed text replaces it, it never commits itself
    void setPreview(const QString &text);
    bool hasPreview() const
    {
        return m_preview;
    }

Q_SIGNALS:
    void activeChanged();
    /// The field changed (activation, reset, deactivation)
    void fieldChanged();
    void textChanged();
    /// The field moved the cursor or changed the text on its own
    void externalChange();
    void profileChanged();

private:
    void updateProfile();
    void echo();
    void armPoll();

    InputPlugin *m_input;
    core::TextMirror m_mirror;
    core::FieldProfile m_profile;
    core::ShortcutKeys m_keys;
    QTimer m_poll;
    Counters m_counters;
    bool m_preview = false;
};
