/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QList>
#include <QString>

#include <functional>
#include <optional>

namespace core
{

/// Text, cursor and anchor of a field; positions are UTF-16 indices into text.
struct TextState {
    QString text;
    int cursor = 0;
    int anchor = 0;

    bool operator==(const TextState &other) const = default;

    int selectionStart() const
    {
        return std::min(cursor, anchor);
    }
    int selectionEnd() const
    {
        return std::max(cursor, anchor);
    }
    bool hasSelection() const
    {
        return cursor != anchor;
    }
};

/// UTF-16 index of a UTF-8 byte offset into @p text (clamped; an offset inside a sequence rounds down).
int utf16Index(const QString &text, int utf8Offset);
/// UTF-8 byte offset of a UTF-16 index into @p text (clamped).
int utf8Offset(const QString &text, int utf16Index);
/// UTF-16 length of the code point that ends at @p index (0 at the start).
int codePointBefore(const QString &text, int index);
/// UTF-16 length of the code point that starts at @p index (0 at the end).
int codePointAfter(const QString &text, int index);

/**
 * The keyboard's copy of the text of the focused field.
 *
 * The field reports its text (surrounding text: text, cursor and anchor in UTF-8 bytes) after changes, usually
 * late and often several times. Every change the keyboard makes is applied to the mirror at once and the
 * expected result is queued; an echo of the field that equals a queued state confirms it (and all before it),
 * an echo equal to the previous echo is a repetition and dropped, any other echo is a change by the field or
 * the user and replaces the mirror.
 *
 * Fields that never report their text after own changes (terminals) are detected by time: when the changes of
 * two separate bursts stay unconfirmed for EchoTimeoutMs, the field is blind. The mirror then holds only what
 * was typed since the last line break or field reset. A later echo that confirms an own change ends that state.
 */
class TextMirror
{
public:
    enum class EchoMode {
        Unknown, ///< no own change has been answered yet
        Echoing, ///< the field reported the result of an own change
        Blind, ///< own changes stayed unanswered
    };

    enum class EchoResult {
        Repeated, ///< same as the previous report, ignored
        Confirmed, ///< confirms own changes; all of them when none are left pending
        External, ///< changed by the field or the user, the mirror follows it
    };

    enum class Key {
        Backspace,
        Return,
        Left,
        Right,
        Home,
        End,
        Other, ///< a key whose effect is not predictable
    };

    static constexpr int EchoTimeoutMs = 300;
    static constexpr int BlindAfterMisses = 2;

    using Clock = std::function<qint64()>;
    explicit TextMirror(Clock clock = {});

    /// A new field: empty mirror, nothing pending, echo behaviour unknown.
    void reset();

    void ownCommit(const QString &text);
    /// Deletes @p before UTF-16 units before and @p after after the cursor, then commits @p text.
    void ownReplace(int before, int after, const QString &text);
    void ownKey(Key key, bool multiline);

    EchoResult echo(const QString &text, int cursorUtf8, int anchorUtf8);

    /// Checks the deadline of pending changes; returns true when the echo mode changed.
    bool poll();
    /// Milliseconds until poll() has something to check, -1 when nothing is pending.
    int msUntilDeadline() const;

    const TextState &state() const
    {
        return m_state;
    }
    EchoMode echoMode() const
    {
        return m_mode;
    }
    bool blind() const
    {
        return m_mode == EchoMode::Blind;
    }
    bool hasPending() const
    {
        return !m_expected.isEmpty() || m_uncertain;
    }
    int misses() const
    {
        return m_misses;
    }
    /// Own text since the last report of the field, line break or reset.
    QString ownLine() const
    {
        return m_ownLine;
    }

    QString textBeforeCursor() const;
    QString textAfterCursor() const;
    QString selectedText() const;

private:
    qint64 now() const;
    void ownChanged();
    void echoAnswered();
    void enterBlind();

    Clock m_clock;
    TextState m_state;
    QList<TextState> m_expected;
    bool m_uncertain = false; // an own change with unknown result is pending
    std::optional<TextState> m_lastEcho;
    qint64 m_deadline = -1;
    int m_misses = 0;
    EchoMode m_mode = EchoMode::Unknown;
    QString m_ownLine;
};

} // namespace core
