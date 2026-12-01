/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "speech/numbers.h"

#include <QTest>

class NumbersEnglishTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void write_data()
    {
        QTest::addColumn<QString>("in");
        QTest::addColumn<QString>("out");
        auto row = [](const char *in, const char *out) {
            QTest::newRow(in) << QString::fromUtf8(in) << QString::fromUtf8(out);
        };
        // small numbers stay words, larger ones become digits
        row("I have two kids and three cats.", "I have two kids and three cats.");
        row("dividing by twelve to obtain", "dividing by 12 to obtain");
        row("lag behind by twenty five to thirty years.", "lag behind by 25 to 30 years.");
        row("roughly ten thousand years ago", "roughly 10,000 years ago");
        row("thirty-four additional incidents", "34 additional incidents");
        row("around eight hundred.", "around 800.");
        row("one hundred and five people", "105 people");
        row("two thousand twenty four", "2024");
        row("three million people", "3,000,000 people");
        // years and decades
        row("in nineteen forty and", "in 1940 and");
        row("in nineteen forty five,", "in 1945,");
        row("since twenty twenty", "since 2020");
        row("in nineteen oh five", "in 1905");
        row("the nineteen fifties", "the 1950s");
        row("back to the eighteen hundreds.", "back to the 1800s.");
        // "hundred", "thousand" and "a" stay words
        row("a hundred times, thousands of", "a hundred times, thousands of");
        row("one hundred percent", "100 percent");
        // units, introducers
        row("five percent", "5 percent");
        row("thirty five millimetre film", "35 millimetre film");
        row("turn to page four", "turn to page 4");
        row("one of them", "one of them");
        row("No one knows, no one came", "No one knows, no one came");
        row("one-third of it", "one-third of it");
        row("one second please", "one second please");
        // decimals, digit sequences
        row("three point five metres", "3.5 metres");
        row("zero point two five", "0.25");
        row("call four oh seven two", "call 4072");
        // ordinals
        row("the first time", "the first time");
        row("on August fifteenth, nineteen forty", "on August 15th, 1940");
        row("the third of May", "the 3rd of May");
        row("you may first ask", "you may first ask");
        row("the twenty first century", "the 21st century");
        row("his fortieth birthday", "his 40th birthday");
        // spoken prices and times stay words
        row("between one fifty and two hundred copies", "between one fifty and 200 copies");
        // punctuation separates numbers
        row("twenty, thirty", "20, 30");
        row("(fifteen)", "(15)");
    }

    void write()
    {
        QFETCH(QString, in);
        QFETCH(QString, out);
        QCOMPARE(speech::writeNumbersEnglish(in), out);
    }
};

QTEST_GUILESS_MAIN(NumbersEnglishTest)

#include "numbersentest.moc"
