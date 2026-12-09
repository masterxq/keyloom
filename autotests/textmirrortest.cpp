/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "core/textmirror.h"
#include "core/fieldprofile.h"

#include <QTest>

using core::FieldProfile;
using core::TextMirror;

// Reports of fields after own changes as seen from the input method (text, cursor and anchor in bytes)
class TextMirrorTest : public QObject
{
    Q_OBJECT

    qint64 m_now = 0;

    TextMirror mirror()
    {
        return TextMirror([this] {
            return m_now;
        });
    }

    static void report(TextMirror &m, const QString &text, int times = 1)
    {
        const int end = text.toUtf8().size();
        for (int i = 0; i < times; ++i) {
            m.echo(text, end, end);
        }
    }

    void wait(TextMirror &m, int ms)
    {
        m_now += ms;
        m.poll();
    }

private Q_SLOTS:
    void init()
    {
        m_now = 0;
    }

    void utf8Conversion()
    {
        const QString t = QStringLiteral("aä😀b");
        QCOMPARE(core::utf8Offset(t, 0), 0);
        QCOMPARE(core::utf8Offset(t, 2), 3);
        QCOMPARE(core::utf8Offset(t, 4), 7);
        QCOMPARE(core::utf16Index(t, 7), 4);
        QCOMPARE(core::utf16Index(t, 5), 2); // inside the emoji: before it
        QCOMPARE(core::utf16Index(t, 100), 5);
        QCOMPARE(core::codePointBefore(t, 4), 2);
    }

    // Qt Quick reports every change twice, late: fast typing keeps the own text
    void lateDoubleEchoes()
    {
        TextMirror m = mirror();
        report(m, QString());
        const QString word = QStringLiteral("Hallo");
        for (const QChar c : word) {
            m.ownCommit(QString(c));
            m_now += 30;
        }
        QCOMPARE(m.state().text, word);
        for (int i = 1; i <= word.size(); ++i) {
            report(m, word.left(i), 2);
            QCOMPARE(m.state().text, word);
        }
        QVERIFY(!m.hasPending());
        QCOMPARE(m.echoMode(), TextMirror::EchoMode::Echoing);
        wait(m, 1000);
        QVERIFY(!m.blind());
    }

    // Qt Widgets: three reports per change
    void tripleEchoes()
    {
        TextMirror m = mirror();
        m.ownCommit(QStringLiteral("a"));
        report(m, QStringLiteral("a"), 3);
        m.ownCommit(QStringLiteral("b"));
        report(m, QStringLiteral("ab"), 3);
        QCOMPARE(m.state().text, QStringLiteral("ab"));
        QVERIFY(!m.hasPending());
    }

    // The user moves the cursor: the report replaces the mirror
    void externalChange()
    {
        TextMirror m = mirror();
        report(m, QStringLiteral("Hallo Welt"));
        QCOMPARE(m.echo(QStringLiteral("Hallo Welt"), 2, 2), TextMirror::EchoResult::External);
        QCOMPARE(m.textBeforeCursor(), QStringLiteral("Ha"));
        m.ownCommit(QStringLiteral("X"));
        QCOMPARE(m.state().text, QStringLiteral("HaXllo Welt"));
        QCOMPARE(m.echo(QStringLiteral("HaXllo Welt"), 3, 3), TextMirror::EchoResult::Confirmed);
    }

    // KTextEditor reports only the line of the cursor: after a line break the new, empty line
    void lineOnly()
    {
        TextMirror m = mirror();
        m.ownCommit(QStringLiteral("Hallo"));
        report(m, QStringLiteral("Hallo"));
        m.ownKey(TextMirror::Key::Return, true);
        QCOMPARE(m.state().text, QStringLiteral("Hallo\n"));
        QCOMPARE(m.echo(QString(), 0, 0), TextMirror::EchoResult::External);
        QCOMPARE(m.state().text, QString());
        m.ownCommit(QStringLiteral("neu"));
        report(m, QStringLiteral("neu"));
        QCOMPARE(m.state().text, QStringLiteral("neu"));
        QVERIFY(!m.blind());
    }

    // A terminal reports its screen line once and never again
    void terminalWithoutEcho()
    {
        TextMirror m = mirror();
        report(m, QStringLiteral("user@host:~$ "));
        m.ownCommit(QStringLiteral("l"));
        m.ownCommit(QStringLiteral("s"));
        wait(m, 350);
        QVERIFY(!m.blind());
        m.ownKey(TextMirror::Key::Return, false);
        wait(m, 350);
        QVERIFY(m.blind());
        QCOMPARE(m.state().text, QString());
        for (const QChar c : QStringLiteral("wort")) {
            m.ownCommit(QString(c));
        }
        m.ownKey(TextMirror::Key::Backspace, false);
        QCOMPARE(m.state().text, QStringLiteral("wor"));
        QCOMPARE(m.state().cursor, 3);
        wait(m, 350);
        QVERIFY(m.blind());
        const FieldProfile p = FieldProfile::from(0, core::purpose::Normal, m.echoMode());
        QVERIFY(p.terminal);
        QVERIFY(!p.predict);
        QVERIFY(!p.learn);
        QCOMPARE(p.caps, FieldProfile::Caps::None);
        QVERIFY(!p.shortcuts);
    }

    // Typed text without any report: blind after two separate bursts, the own line stays
    void blindKeepsOwnLine()
    {
        TextMirror m = mirror();
        m.ownCommit(QStringLiteral("ab"));
        wait(m, 350);
        m.ownCommit(QStringLiteral("c"));
        wait(m, 350);
        QVERIFY(m.blind());
        QCOMPARE(m.state().text, QStringLiteral("abc"));
    }

    // A slow field is not blind after one late report, and a later report ends the blind state
    void slowFieldRecovers()
    {
        TextMirror m = mirror();
        report(m, QString());
        m.ownCommit(QStringLiteral("a"));
        wait(m, 350);
        QVERIFY(!m.blind());
        report(m, QStringLiteral("a"));
        m.ownCommit(QStringLiteral("b"));
        report(m, QStringLiteral("ab"));
        QCOMPARE(m.echoMode(), TextMirror::EchoMode::Echoing);

        m.ownCommit(QStringLiteral("c"));
        wait(m, 350);
        m.ownCommit(QStringLiteral("d"));
        wait(m, 350);
        QVERIFY(m.blind());
        report(m, QStringLiteral("abcd"));
        QVERIFY(!m.blind());
        QCOMPARE(m.state().text, QStringLiteral("abcd"));
    }

    // Browsers send hint 0 for ordinary fields; with reports they get suggestions
    void hintZeroWithEcho()
    {
        TextMirror m = mirror();
        m.ownCommit(QStringLiteral("a"));
        report(m, QStringLiteral("a"));
        const FieldProfile p = FieldProfile::from(0, core::purpose::Normal, m.echoMode());
        QVERIFY(p.predict);
        QVERIFY(p.learn);
        QCOMPARE(p.caps, FieldProfile::Caps::Sentences);
        QVERIFY(p.shortcuts);
    }

    void profiles()
    {
        const auto unknown = TextMirror::EchoMode::Unknown;
        // Qt: ImhNoPredictiveText leaves capitalization only
        FieldProfile p = FieldProfile::from(core::hint::AutoCapitalization, core::purpose::Normal, unknown);
        QVERIFY(!p.predict);
        QCOMPARE(p.caps, FieldProfile::Caps::Sentences);
        p = FieldProfile::from(0xc0, core::purpose::Password, unknown);
        QVERIFY(p.secret);
        QVERIFY(!p.predict);
        QCOMPARE(p.caps, FieldProfile::Caps::None);
        p = FieldProfile::from(0x7, core::purpose::Email, unknown);
        QCOMPARE(p.variant, FieldProfile::Variant::Email);
        QVERIFY(!p.predict);
        p = FieldProfile::from(0x7, core::purpose::Date, unknown);
        QCOMPARE(p.variant, FieldProfile::Variant::Number);
        p = FieldProfile::from(0x7, core::purpose::Phone, unknown);
        QCOMPARE(p.variant, FieldProfile::Variant::Phone);
        p = FieldProfile::from(0x7, core::purpose::Name, unknown);
        QVERIFY(p.predict);
        QVERIFY(!p.learn);
        QCOMPARE(p.caps, FieldProfile::Caps::Words);
        p = FieldProfile::from(0x7, core::purpose::Terminal, unknown);
        QVERIFY(p.terminal);
        QVERIFY(!p.predict);
    }

    // A committed text replaces the selection; deletions count from its edges
    void selection()
    {
        TextMirror m = mirror();
        m.echo(QStringLiteral("eins zwei drei"), 5, 9);
        QCOMPARE(m.selectedText(), QStringLiteral("zwei"));
        m.ownCommit(QStringLiteral(" "));
        QCOMPARE(m.state().text, QStringLiteral("eins   drei"));
        m.ownReplace(1, 0, QString());
        QCOMPARE(m.state().text, QStringLiteral("eins  drei"));
        QCOMPARE(m.state().cursor, 5);
    }

    void replaceWord()
    {
        TextMirror m = mirror();
        m.echo(QStringLiteral("Das Hasu ist"), 6, 6);
        m.ownReplace(2, 2, QStringLiteral("Haus"));
        QCOMPARE(m.state().text, QStringLiteral("Das Haus ist"));
        QCOMPARE(m.state().cursor, 8);
    }

    void cursorKeys()
    {
        TextMirror m = mirror();
        m.echo(QStringLiteral("ab\ncd"), 4, 4);
        m.ownKey(TextMirror::Key::Home, true);
        QCOMPARE(m.state().cursor, 3);
        m.ownKey(TextMirror::Key::End, true);
        QCOMPARE(m.state().cursor, 5);
        m.ownKey(TextMirror::Key::Left, true);
        m.ownKey(TextMirror::Key::Left, true);
        m.ownKey(TextMirror::Key::Left, true);
        QCOMPARE(m.state().cursor, 2);
        // Several pending cursor moves are confirmed in order
        report(m, QStringLiteral("ab\ncd"), 1);
        QCOMPARE(m.echo(QStringLiteral("ab\ncd"), 4, 4), TextMirror::EchoResult::Confirmed);
        QCOMPARE(m.echo(QStringLiteral("ab\ncd"), 3, 3), TextMirror::EchoResult::Confirmed);
        QCOMPARE(m.echo(QStringLiteral("ab\ncd"), 2, 2), TextMirror::EchoResult::Confirmed);
        QVERIFY(!m.hasPending());
    }
};

QTEST_GUILESS_MAIN(TextMirrorTest)

#include "textmirrortest.moc"
