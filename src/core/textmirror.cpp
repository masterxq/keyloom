/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "textmirror.h"

#include <algorithm>
#include <chrono>

namespace core
{

int utf16Index(const QString &text, int utf8Offset)
{
    int bytes = 0;
    int i = 0;
    while (i < text.size()) {
        const char32_t cp = text.at(i).isHighSurrogate() && i + 1 < text.size() ? QChar::surrogateToUcs4(text.at(i), text.at(i + 1)) : text.at(i).unicode();
        const int len = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
        if (bytes + len > utf8Offset) {
            break;
        }
        bytes += len;
        i += cp >= 0x10000 ? 2 : 1;
    }
    return i;
}

int utf8Offset(const QString &text, int utf16Index)
{
    return text.left(std::clamp(utf16Index, 0, int(text.size()))).toUtf8().size();
}

int codePointBefore(const QString &text, int index)
{
    if (index <= 0 || index > text.size()) {
        return 0;
    }
    if (index >= 2 && text.at(index - 1).isLowSurrogate() && text.at(index - 2).isHighSurrogate()) {
        return 2;
    }
    return 1;
}

int codePointAfter(const QString &text, int index)
{
    if (index < 0 || index >= text.size()) {
        return 0;
    }
    if (index + 1 < text.size() && text.at(index).isHighSurrogate() && text.at(index + 1).isLowSurrogate()) {
        return 2;
    }
    return 1;
}

TextMirror::TextMirror(Clock clock)
    : m_clock(std::move(clock))
{
}

qint64 TextMirror::now() const
{
    if (m_clock) {
        return m_clock();
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void TextMirror::reset()
{
    m_state = {};
    m_expected.clear();
    m_uncertain = false;
    m_lastEcho.reset();
    m_deadline = -1;
    m_misses = 0;
    m_mode = EchoMode::Unknown;
    m_ownLine.clear();
}

void TextMirror::ownChanged()
{
    if (m_mode == EchoMode::Blind) {
        m_ownLine = m_state.text;
    }
    if (m_deadline < 0) {
        m_deadline = now() + EchoTimeoutMs;
    }
}

void TextMirror::ownCommit(const QString &text)
{
    ownReplace(0, 0, text);
}

void TextMirror::ownReplace(int before, int after, const QString &text)
{
    const TextState old = m_state;
    QString &t = m_state.text;
    // Deletions count from the edges of a selection, the committed text replaces the selection
    const int selStart = m_state.selectionStart();
    const int selEnd = m_state.selectionEnd();
    const int delAfter = std::clamp(after, 0, int(t.size()) - selEnd);
    t.remove(selEnd, delAfter);
    const int delBefore = std::clamp(before, 0, selStart);
    t.remove(selStart - delBefore, delBefore);
    const int start = selStart - delBefore;
    t.replace(start, selEnd - selStart, text);
    m_state.cursor = m_state.anchor = start + int(text.size());

    if (m_mode != EchoMode::Blind) {
        m_ownLine.chop(std::min(delBefore, int(m_ownLine.size())));
        m_ownLine += text;
    }
    if (m_state != old) {
        m_expected.append(m_state);
    }
    ownChanged();
}

void TextMirror::ownKey(Key key, bool multiline)
{
    const TextState old = m_state;
    QString &t = m_state.text;
    switch (key) {
    case Key::Backspace:
        if (m_state.hasSelection()) {
            ownReplace(0, 0, QString());
            return;
        }
        if (m_state.cursor > 0) {
            const int n = codePointBefore(t, m_state.cursor);
            t.remove(m_state.cursor - n, n);
            m_state.cursor -= n;
            m_state.anchor = m_state.cursor;
        }
        if (m_mode != EchoMode::Blind && !m_ownLine.isEmpty()) {
            m_ownLine.chop(codePointBefore(m_ownLine, m_ownLine.size()));
        }
        break;
    case Key::Return:
        m_ownLine.clear();
        if (m_mode == EchoMode::Blind) {
            // A terminal takes the line; what follows starts a new one
            m_state = {};
        } else if (multiline) {
            ownReplace(0, 0, QStringLiteral("\n"));
            m_ownLine.clear();
            return;
        } else {
            // Single line fields submit, move focus or ignore the key
            m_uncertain = true;
            ownChanged();
            return;
        }
        break;
    case Key::Left:
        if (m_state.hasSelection()) {
            m_state.cursor = m_state.selectionStart();
        } else {
            m_state.cursor -= codePointBefore(t, m_state.cursor);
        }
        m_state.anchor = m_state.cursor;
        break;
    case Key::Right:
        if (m_state.hasSelection()) {
            m_state.cursor = m_state.selectionEnd();
        } else {
            m_state.cursor += codePointAfter(t, m_state.cursor);
        }
        m_state.anchor = m_state.cursor;
        break;
    case Key::Home: {
        const int nl = m_state.cursor > 0 ? int(t.lastIndexOf(QLatin1Char('\n'), m_state.cursor - 1)) : -1;
        m_state.cursor = m_state.anchor = nl + 1;
        break;
    }
    case Key::End: {
        const int nl = int(t.indexOf(QLatin1Char('\n'), m_state.cursor));
        m_state.cursor = m_state.anchor = nl < 0 ? int(t.size()) : nl;
        break;
    }
    case Key::Other:
        m_uncertain = true;
        ownChanged();
        return;
    }
    if (m_state != old) {
        m_expected.append(m_state);
    }
    ownChanged();
}

void TextMirror::echoAnswered()
{
    m_misses = 0;
    m_mode = EchoMode::Echoing;
}

TextMirror::EchoResult TextMirror::echo(const QString &text, int cursorUtf8, int anchorUtf8)
{
    const TextState e{text, utf16Index(text, cursorUtf8), utf16Index(text, anchorUtf8)};
    if (m_lastEcho && *m_lastEcho == e) {
        return EchoResult::Repeated;
    }
    m_lastEcho = e;

    const int i = int(m_expected.indexOf(e));
    if (i >= 0) {
        m_expected.remove(0, i + 1);
        echoAnswered();
        if (m_expected.isEmpty() && !m_uncertain) {
            m_state = e;
            m_deadline = -1;
            m_ownLine.clear();
        } else {
            m_deadline = now() + EchoTimeoutMs;
        }
        return EchoResult::Confirmed;
    }
    if (m_uncertain && m_expected.isEmpty()) {
        // The result of an own change with unknown effect
        m_uncertain = false;
        m_state = e;
        m_deadline = -1;
        m_ownLine.clear();
        echoAnswered();
        return EchoResult::Confirmed;
    }
    // Changed by the field or the user; a field taken for blind reports again
    m_expected.clear();
    m_uncertain = false;
    m_deadline = -1;
    m_state = e;
    m_ownLine.clear();
    if (m_mode == EchoMode::Blind) {
        m_mode = EchoMode::Unknown;
        m_misses = 0;
    }
    return EchoResult::External;
}

bool TextMirror::poll()
{
    if (m_deadline < 0 || now() < m_deadline) {
        return false;
    }
    m_deadline = -1;
    if (!hasPending()) {
        return false;
    }
    m_expected.clear();
    m_uncertain = false;
    ++m_misses;
    if (m_misses >= BlindAfterMisses && m_mode != EchoMode::Blind) {
        enterBlind();
        return true;
    }
    return false;
}

int TextMirror::msUntilDeadline() const
{
    if (m_deadline < 0) {
        return -1;
    }
    return int(std::max<qint64>(0, m_deadline - now()));
}

void TextMirror::enterBlind()
{
    m_mode = EchoMode::Blind;
    m_state = {m_ownLine, int(m_ownLine.size()), int(m_ownLine.size())};
}

QString TextMirror::textBeforeCursor() const
{
    return m_state.text.left(m_state.cursor);
}

QString TextMirror::textAfterCursor() const
{
    return m_state.text.mid(m_state.cursor);
}

QString TextMirror::selectedText() const
{
    return m_state.text.mid(m_state.selectionStart(), m_state.selectionEnd() - m_state.selectionStart());
}

} // namespace core
