/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

// predict-eval <model> "text"           prints the suggestions for the text before the cursor
// predict-eval <model> --eval <file>    simulates typing every sentence of the file (one per line, last tab column)
//                                       and reports next-word accuracy, keystroke savings and query time
// predict-eval <model> --learn <file> --eval <file2>   learns file first (user counts), then evaluates file2
// --lang <code> selects the key arrangement for corrections (default de)

#include "../src/prediction/predictor.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QRegularExpression>
#include <QTextStream>

#include <cstdio>

using prediction::Predictor;

static QStringList readSentences(const QString &path, int limit)
{
    QStringList out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return out;
    }
    QTextStream in(&f);
    while (!in.atEnd() && out.size() < limit) {
        QString l = in.readLine();
        if (l.contains(QLatin1Char('\t'))) {
            const QStringList p = l.split(QLatin1Char('\t'));
            l = p.size() >= 3 ? p[2] : p.last();
        }
        if (!l.trimmed().isEmpty()) {
            out << l.trimmed();
        }
    }
    return out;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() < 3) {
        std::fprintf(stderr, "usage: predict-eval <model> \"text\" | --eval <file> [--learn <file>] [--lang <code>]\n");
        return 2;
    }
    const int langIndex = args.indexOf(QStringLiteral("--lang"));
    Predictor p(langIndex > 0 ? args.value(langIndex + 1) : QStringLiteral("de"));
    QElapsedTimer lt;
    lt.start();
    if (!p.loadBaseModel(args[1])) {
        std::fprintf(stderr, "cannot load %s\n", qPrintable(args[1]));
        return 1;
    }
    std::fprintf(stderr, "model loaded in %lld ms\n", lt.elapsed());

    const int li = args.indexOf(QStringLiteral("--learn"));
    if (li > 0 && li + 1 < args.size()) {
        const QStringList ls = readSentences(args[li + 1], 1000000);
        for (const QString &s : ls) {
            static const QRegularExpression sep(QStringLiteral("(?<=[\\w'])(?=[\\s,.;:!?])"));
            // learn after every word: feed the prefix up to and including the separator
            int pos = 0;
            QRegularExpressionMatchIterator it = sep.globalMatch(s);
            while (it.hasNext()) {
                const auto m = it.next();
                pos = m.capturedStart();
                p.learn(s.left(pos + 1));
            }
            p.learn(s + QLatin1Char(' '));
        }
        std::fprintf(stderr, "learned %lld sentences\n", qlonglong(ls.size()));
    }

    const int ei = args.indexOf(QStringLiteral("--eval"));
    if (ei < 0) {
        for (const auto &s : p.suggest(args[2])) {
            std::printf("%s\t%.3f%s\n", qPrintable(s.text), s.score, s.correction ? "\t(correction)" : "");
        }
        return 0;
    }

    const QStringList sentences = readSentences(args.value(ei + 1), 300);
    static const QRegularExpression wordRe(QStringLiteral("[^\\W_]+(?:['\\-][^\\W_]+)*"));
    long words = 0, next1 = 0, next3 = 0, chars = 0, saved = 0, queries = 0;
    qint64 nanos = 0, worst = 0;
    QElapsedTimer t;
    for (const QString &s : sentences) {
        QRegularExpressionMatchIterator it = wordRe.globalMatch(s);
        while (it.hasNext()) {
            const auto m = it.next();
            const QString w = m.captured(0);
            const QString before = s.left(m.capturedStart());
            ++words;
            chars += w.size() + 1; // the word and the space after it
            int found = -1;
            for (int k = 0; k <= w.size() && found < 0; ++k) {
                t.start();
                const auto sug = p.suggest(before + w.left(k));
                const qint64 ns = t.nsecsElapsed();
                nanos += ns;
                worst = std::max(worst, ns);
                ++queries;
                for (int i = 0; i < sug.size(); ++i) {
                    if (sug[i].text.compare(w, Qt::CaseInsensitive) == 0) {
                        if (k == 0) {
                            next3++;
                            if (i == 0) {
                                next1++;
                            }
                        }
                        found = k;
                        break;
                    }
                }
            }
            if (found >= 0) {
                // typed k letters plus one tap on the suggestion (which adds the space)
                saved += (w.size() + 1) - (found + 1);
            }
        }
    }
    std::printf("sentences %lld, words %ld, next word top-1 %.1f %%, top-3 %.1f %%, keystroke savings %.1f %%, query %.2f ms mean, %.1f ms max\n",
                qlonglong(sentences.size()),
                words,
                100.0 * next1 / words,
                100.0 * next3 / words,
                100.0 * saved / chars,
                nanos / 1e6 / queries,
                worst / 1e6);
    return 0;
}
