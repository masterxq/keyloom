/*
    SPDX-FileCopyrightText: 2024 Aleix Pol i Gonzalez <aleixpol@kde.org>
    SPDX-FileCopyrightText: 2024 David Edmundson <davidedmundson@kde.org>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "inputplugin.h"
#include "inputmethod_p.h"

#include <QDateTime>

InputPlugin::InputPlugin(InputMethod *inputMethod)
{
    connect(inputMethod, &InputMethod::deactivate, this, &InputPlugin::deactivate);
    connect(inputMethod, &InputMethod::activate, this, &InputPlugin::activated);
    connect(inputMethod, &InputMethod::activityChanged, this, [this, inputMethod]() {
        if (m_context) {
            disconnect(m_context.get(), nullptr, this, nullptr);
        }
        m_context = inputMethod->activeContext();
        if (m_context) {
            connect(m_context.get(), &InputMethodContext::receivedCommit, this, &InputPlugin::receivedCommit);
            connect(m_context.get(), &InputMethodContext::surroundingTextChanged, this, &InputPlugin::surroundingTextChanged);
            connect(m_context.get(), &InputMethodContext::contentTypeChanged, this, &InputPlugin::contentTypeChanged);
            connect(m_context.get(), &InputMethodContext::reset, this, &InputPlugin::resetRequested);
            connect(m_context.get(), &InputMethodContext::preferredLanguageChanged, this, &InputPlugin::preferredLanguageChanged);
            if (!m_modifiersMap.isEmpty()) {
                m_context->modifiers_map(m_modifiersMap);
            }
        }
        Q_EMIT contextChanged();
    });
}

InputPlugin::~InputPlugin()
{
}

void InputPlugin::setPreEditString(const QString &text)
{
    if (!m_context) {
        return;
    }
    m_context->preedit_string(m_context->m_latestSerial, text, QString());
}

void InputPlugin::setPreEditCursor(int cursorPosition)
{
    if (!m_context) {
        return;
    }
    m_context->preedit_cursor(cursorPosition);
}

void InputPlugin::deleteSurroundingText(int index, int length)
{
    if (!m_context) {
        return;
    }
    m_context->delete_surrounding_text(index, length);
}

void InputPlugin::commit(const QString &text)
{
    if (!m_context) {
        return;
    }
    m_context->commit_string(m_context->m_latestSerial, text);
}

static uint32_t timestamp()
{
    return uint32_t(QDateTime::currentMSecsSinceEpoch());
}

void InputPlugin::keysym(uint sym, uint modifiers)
{
    if (!m_context) {
        return;
    }
    const uint32_t t = timestamp();
    m_context->keysym(m_context->m_latestSerial, t, sym, Pressed, modifiers);
    m_context->keysym(m_context->m_latestSerial, t, sym, Released, modifiers);
}

void InputPlugin::setModifiersMap(const QStringList &names)
{
    // wl_array of null-terminated names
    m_modifiersMap.clear();
    for (const QString &n : names) {
        m_modifiersMap += n.toLatin1();
        m_modifiersMap += '\0';
    }
    if (m_context) {
        m_context->modifiers_map(m_modifiersMap);
    }
}

void InputPlugin::key(quint32 keycode, KeyState state)
{
    if (!m_context) {
        return;
    }
    m_context->key(m_context->m_latestSerial, timestamp(), keycode, state);
}

void InputPlugin::modifiers(quint32 depressed, quint32 group)
{
    if (!m_context) {
        return;
    }
    m_context->modifiers(m_context->m_latestSerial, depressed, 0, 0, group);
}

InputPlugin::ContentHint InputPlugin::contentHint() const
{
    if (!m_context) {
        return InputPlugin::content_hint_none;
    }
    return m_context->m_contentHint;
}

InputPlugin::ContentPurpose InputPlugin::contentPurpose() const
{
    if (!m_context) {
        return InputPlugin::content_purpose_normal;
    }
    return m_context->m_contentPurpose;
}

QString InputPlugin::surroundingText() const
{
    if (!m_context) {
        return QString();
    }
    return m_context->m_text;
}

uint32_t InputPlugin::cursorPos() const
{
    if (!m_context) {
        return 0;
    }
    return m_context->m_cursor;
}

uint32_t InputPlugin::anchorPos() const
{
    if (!m_context) {
        return 0;
    }
    return m_context->m_anchor;
}

#include "moc_inputplugin.cpp"
