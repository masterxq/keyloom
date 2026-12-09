/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "fieldsession.h"
#include "inputplugin.h"

#include <xkbcommon/xkbcommon-keysyms.h>

using core::TextMirror;

FieldSession::FieldSession(InputPlugin *input, QObject *parent)
    : QObject(parent)
    , m_input(input)
{
    m_poll.setSingleShot(true);
    connect(&m_poll, &QTimer::timeout, this, [this] {
        if (m_mirror.poll()) {
            updateProfile();
            Q_EMIT textChanged();
        }
        armPoll();
    });

    connect(m_input, &InputPlugin::contextChanged, this, [this] {
        if (m_input->hasContext()) {
            ++m_counters.activate;
        } else {
            ++m_counters.deactivate;
        }
        m_mirror.reset();
        m_preview = false;
        updateProfile();
        Q_EMIT activeChanged();
        Q_EMIT fieldChanged();
        Q_EMIT textChanged();
    });
    connect(m_input, &InputPlugin::resetRequested, this, [this] {
        ++m_counters.reset;
        // The field changed or was changed by the application; its new text follows
        m_mirror.reset();
        m_preview = false;
        updateProfile();
        Q_EMIT fieldChanged();
        Q_EMIT textChanged();
    });
    connect(m_input, &InputPlugin::contentTypeChanged, this, &FieldSession::updateProfile);
    connect(m_input, &InputPlugin::surroundingTextChanged, this, &FieldSession::echo);
    connect(m_input, &InputPlugin::receivedCommit, this, [this] {
        ++m_counters.commitState;
    });
}

bool FieldSession::active() const
{
    return m_input->hasContext();
}

uint32_t FieldSession::contentHint() const
{
    return m_input->contentHint();
}

uint32_t FieldSession::contentPurpose() const
{
    return m_input->contentPurpose();
}

void FieldSession::updateProfile()
{
    const core::FieldProfile p = core::FieldProfile::from(m_input->contentHint(), m_input->contentPurpose(), m_mirror.echoMode());
    const bool changed = p.variant != m_profile.variant || p.caps != m_profile.caps || p.secret != m_profile.secret || p.terminal != m_profile.terminal
        || p.predict != m_profile.predict || p.learn != m_profile.learn || p.autoCorrect != m_profile.autoCorrect || p.multiline != m_profile.multiline
        || p.shortcuts != m_profile.shortcuts;
    m_profile = p;
    if (changed) {
        Q_EMIT profileChanged();
    }
}

void FieldSession::echo()
{
    ++m_counters.surrounding;
    const auto r = m_mirror.echo(m_input->surroundingText(), int(m_input->cursorPos()), int(m_input->anchorPos()));
    if (r == TextMirror::EchoResult::Repeated) {
        ++m_counters.repeatedEchoes;
        return;
    }
    updateProfile();
    armPoll();
    Q_EMIT textChanged();
    if (r == TextMirror::EchoResult::External) {
        Q_EMIT externalChange();
    }
}

void FieldSession::armPoll()
{
    const int ms = m_mirror.msUntilDeadline();
    if (ms < 0) {
        m_poll.stop();
    } else {
        m_poll.start(ms + 1);
    }
}

bool FieldSession::canCopy() const
{
    if (!active() || m_profile.secret || m_mirror.blind() || m_mirror.hasPending()) {
        return false;
    }
    const core::TextState &s = m_mirror.state();
    return s.hasSelection() && s.selectionEnd() <= s.text.size();
}

void FieldSession::commitText(const QString &text)
{
    if (!active()) {
        return;
    }
    m_preview = false;
    m_mirror.ownCommit(text);
    m_input->commit(text);
    armPoll();
    Q_EMIT textChanged();
}

void FieldSession::replaceAround(int before, int after, const QString &text)
{
    if (!active()) {
        return;
    }
    const core::TextState &s = m_mirror.state();
    const int start = s.selectionStart();
    const int end = s.selectionEnd();
    before = std::clamp(before, 0, start);
    after = std::clamp(after, 0, int(s.text.size()) - end);
    const int beforeBytes = core::utf8Offset(s.text, start) - core::utf8Offset(s.text, start - before);
    const int afterBytes = core::utf8Offset(s.text, end + after) - core::utf8Offset(s.text, end);
    if (beforeBytes + afterBytes > 0) {
        m_input->deleteSurroundingText(-beforeBytes, beforeBytes + afterBytes);
    }
    // text-input-v2 clients apply the deletion with the next commit
    m_preview = false;
    m_mirror.ownReplace(before, after, text);
    m_input->commit(text);
    armPoll();
    Q_EMIT textChanged();
}

void FieldSession::sendKey(uint32_t keysym)
{
    if (!active()) {
        return;
    }
    TextMirror::Key k = TextMirror::Key::Other;
    switch (keysym) {
    case XKB_KEY_BackSpace:
        k = TextMirror::Key::Backspace;
        break;
    case XKB_KEY_Return:
    case XKB_KEY_KP_Enter:
        k = TextMirror::Key::Return;
        break;
    case XKB_KEY_Left:
        k = TextMirror::Key::Left;
        break;
    case XKB_KEY_Right:
        k = TextMirror::Key::Right;
        break;
    case XKB_KEY_Home:
        k = TextMirror::Key::Home;
        break;
    case XKB_KEY_End:
        k = TextMirror::Key::End;
        break;
    default:
        break;
    }
    m_mirror.ownKey(k, m_profile.multiline);
    m_input->keysym(keysym);
    armPoll();
    Q_EMIT textChanged();
}

bool FieldSession::sendShortcut(uint32_t keysym, bool ctrl, bool shift)
{
    if (!active() || !m_profile.shortcuts) {
        return false;
    }
    const auto key = m_keys.find(keysym, true);
    if (!key) {
        return false;
    }
    const uint32_t mods = (ctrl ? m_keys.controlMask() : 0) | ((shift || key->shift) ? m_keys.shiftMask() : 0);
    m_input->modifiers(mods);
    m_input->key(key->evdevCode, InputPlugin::Pressed);
    m_input->key(key->evdevCode, InputPlugin::Released);
    m_input->modifiers(0);
    m_mirror.ownKey(TextMirror::Key::Other, m_profile.multiline);
    armPoll();
    Q_EMIT textChanged();
    return true;
}

void FieldSession::setPreview(const QString &text)
{
    if (!active()) {
        return;
    }
    m_input->setPreEditCursor(text.toUtf8().size());
    m_input->setPreEditString(text);
    m_preview = !text.isEmpty();
}

#include "moc_fieldsession.cpp"
