/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "speech/numbers.h"

#include <QTest>

class NumbersTest : public QObject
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
        row("Ich habe zwei Kinder und drei Katzen.", "Ich habe zwei Kinder und drei Katzen.");
        row("geteilt durch zwölf, um", "geteilt durch zwölf, um");
        row("mit mehr als siebzig messerscharfen Zähnen", "mit mehr als 70 messerscharfen Zähnen");
        row("etwa dreißigtausend gefleckte Hirsche", "etwa 30.000 gefleckte Hirsche");
        row("insgesamt dreihundertdreißigtausend Leute", "insgesamt 330.000 Leute");
        row("zwischen hundertfünfzig und zweihundert Kopien", "zwischen 150 und 200 Kopien");
        row("Seite einhundertneun", "Seite 109");
        row("vierhundertdrei fährt", "403 fährt");
        // years
        row("Nachdem der Damm neunzehnhundertunddreiundsechzig erbaut", "Nachdem der Damm 1963 erbaut");
        row("im März zweitausendsiebzehn.", "im März 2017.");
        row("Oravec zweitausend zwei.", "Oravec 2002.");
        row("neunzehnhundert vierzig", "1940");
        // the articles and hundert/tausend on their own stay words
        row("Ich hätte gern ein Brot und eine Milch.", "Ich hätte gern ein Brot und eine Milch.");
        row("Tausend Dank und hundert Grüße", "Tausend Dank und hundert Grüße");
        row("hundert Prozent", "100 Prozent");
        // units, introducers, times
        row("Ganze zwanzig Prozent des Wassers", "Ganze 20 Prozent des Wassers");
        row("Das kostet fünf Euro.", "Das kostet 5 Euro.");
        row("über achtzig Kilometer vom", "über 80 Kilometer vom");
        row("Der Zug fährt von Gleis zwei.", "Der Zug fährt von Gleis 2.");
        row("Sie ist die Nummer eins.", "Sie ist die Nummer eins.");
        row("Wir treffen uns um acht Uhr.", "Wir treffen uns um 8 Uhr.");
        row("um vierzehn Uhr dreißig im Büro", "um 14:30 Uhr im Büro");
        row("um ein Uhr fünf", "um 1:05 Uhr");
        row("Es ist halb drei.", "Es ist halb drei.");
        // decimals and digit sequences
        row("drei Komma fünf Prozent", "3,5 Prozent");
        row("null Komma null fünf Millimeter", "0,05 Millimeter");
        row("Meine Nummer ist null eins sieben drei.", "Meine Nummer ist 0173.");
        row("eins, zwei, drei", "eins, zwei, drei");
        // ordinals
        row("Am fünfzehnten August neunzehnhundertvierzig fielen", "Am 15. August 1940 fielen");
        row("am einundzwanzigsten Januar antreten.", "am 21. Januar antreten.");
        row("am dritten Mai", "am 3. Mai");
        row("Der dritte Versuch klappte.", "Der dritte Versuch klappte.");
        row("im neunzehnten Jahrhundert", "im 19. Jahrhundert");
        row("Er wurde Zwanzigster.", "Er wurde 20.");
        // decades
        row("in seinen zwanziger Jahren", "in seinen 20er Jahren");
        row("in den Achtzigern", "in den 80ern");
        // words that only look like numbers
        row("Ich achte darauf, die Einheit zu wahren.", "Ich achte darauf, die Einheit zu wahren.");
        row("Die Seite ist weiß.", "Die Seite ist weiß.");
        row("„Neunzehn“ sagte er", "„19“ sagte er");
    }

    void write()
    {
        QFETCH(QString, in);
        QFETCH(QString, out);
        QCOMPARE(speech::writeNumbers(in), out);
    }
};

QTEST_GUILESS_MAIN(NumbersTest)

#include "numberstest.moc"
