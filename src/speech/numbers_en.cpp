/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "numbers.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QStringList>

#include <optional>

using namespace Qt::Literals::StringLiterals;

namespace speech
{
namespace
{

enum class Kind {
    Unit, // zero .. nine
    Teen, // ten .. nineteen
    Tens, // twenty .. ninety
    Hundred,
    Scale, // thousand, million, billion
    And,
};

struct Word {
    Kind kind;
    qint64 value;
    bool ordinal = false;
};

const QHash<QString, Word> &lexicon()
{
    static const QHash<QString, Word> l = [] {
        QHash<QString, Word> h;
        const QStringList units = {u"zero"_s, u"one"_s, u"two"_s, u"three"_s, u"four"_s, u"five"_s, u"six"_s, u"seven"_s, u"eight"_s, u"nine"_s};
        const QStringList unitOrdinals = {{}, u"first"_s, u"second"_s, u"third"_s, u"fourth"_s, u"fifth"_s, u"sixth"_s, u"seventh"_s, u"eighth"_s, u"ninth"_s};
        for (int i = 0; i < 10; ++i) {
            h.insert(units[i], {Kind::Unit, i});
            if (i > 0) {
                h.insert(unitOrdinals[i], {Kind::Unit, i, true});
            }
        }
        const QStringList teens =
            {u"ten"_s, u"eleven"_s, u"twelve"_s, u"thirteen"_s, u"fourteen"_s, u"fifteen"_s, u"sixteen"_s, u"seventeen"_s, u"eighteen"_s, u"nineteen"_s};
        for (int i = 0; i < 10; ++i) {
            h.insert(teens[i], {Kind::Teen, 10 + i});
        }
        h.insert(u"tenth"_s, {Kind::Teen, 10, true});
        h.insert(u"eleventh"_s, {Kind::Teen, 11, true});
        h.insert(u"twelfth"_s, {Kind::Teen, 12, true});
        for (int i = 3; i < 10; ++i) {
            h.insert(teens[i] + u"th"_s, {Kind::Teen, 10 + i, true});
        }
        const QStringList tens = {u"twenty"_s, u"thirty"_s, u"forty"_s, u"fifty"_s, u"sixty"_s, u"seventy"_s, u"eighty"_s, u"ninety"_s};
        for (int i = 0; i < tens.size(); ++i) {
            h.insert(tens[i], {Kind::Tens, 20 + 10 * i});
            h.insert(tens[i].chopped(1) + u"ieth"_s, {Kind::Tens, 20 + 10 * i, true});
        }
        h.insert(u"hundred"_s, {Kind::Hundred, 100});
        h.insert(u"hundredth"_s, {Kind::Hundred, 100, true});
        h.insert(u"thousand"_s, {Kind::Scale, 1000});
        h.insert(u"thousandth"_s, {Kind::Scale, 1000, true});
        h.insert(u"million"_s, {Kind::Scale, 1000000});
        h.insert(u"billion"_s, {Kind::Scale, 1000000000});
        h.insert(u"and"_s, {Kind::And, 0});
        return h;
    }();
    return l;
}

const QSet<QString> &units()
{
    static const QSet<QString> s = {
        u"percent"_s,     u"per"_s,         u"degrees"_s,    u"degree"_s,     u"celsius"_s,     u"fahrenheit"_s,  u"kelvin"_s,     u"km"_s,
        u"kilometres"_s,  u"kilometers"_s,  u"kilometre"_s,  u"kilometer"_s,  u"metres"_s,      u"meters"_s,      u"metre"_s,      u"meter"_s,
        u"centimetres"_s, u"centimeters"_s, u"centimetre"_s, u"centimeter"_s, u"millimetres"_s, u"millimeters"_s, u"millimetre"_s, u"millimeter"_s,
        u"mm"_s,          u"cm"_s,          u"miles"_s,      u"mile"_s,       u"feet"_s,        u"foot"_s,        u"inches"_s,     u"inch"_s,
        u"yards"_s,       u"kilograms"_s,   u"kilogram"_s,   u"kilos"_s,      u"kilo"_s,        u"kg"_s,          u"grams"_s,      u"gram"_s,
        u"ounces"_s,      u"tons"_s,        u"tonnes"_s,     u"litres"_s,     u"liters"_s,      u"litre"_s,       u"liter"_s,      u"gallons"_s,
        u"dollars"_s,     u"dollar"_s,      u"euros"_s,      u"euro"_s,       u"cents"_s,       u"cent"_s,        u"pounds"_s,     u"pence"_s,
        u"volts"_s,       u"volt"_s,        u"watts"_s,      u"watt"_s,       u"kilowatts"_s,   u"kilowatt"_s,    u"amps"_s,       u"hertz"_s,
        u"megahertz"_s,   u"gigahertz"_s,   u"bytes"_s,      u"kilobytes"_s,  u"megabytes"_s,   u"gigabytes"_s,   u"terabytes"_s,  u"bits"_s,
        u"mph"_s,         u"hectares"_s,    u"acres"_s,
    };
    return s;
}

/// Words after which a number is written in digits ("page four", "platform two").
const QSet<QString> &introducers()
{
    static const QSet<QString> s = {
        u"page"_s,  u"pages"_s,   u"number"_s,  u"chapter"_s, u"platform"_s, u"gate"_s,  u"room"_s,  u"line"_s,   u"bus"_s,
        u"route"_s, u"version"_s, u"episode"_s, u"season"_s,  u"volume"_s,   u"level"_s, u"table"_s, u"figure"_s, u"floor"_s,
        u"exit"_s,  u"section"_s, u"article"_s, u"step"_s,    u"track"_s,    u"seat"_s,  u"row"_s,
    };
    return s;
}

const QSet<QString> &months()
{
    static const QSet<QString> s = {
        u"january"_s,
        u"february"_s,
        u"march"_s,
        u"april"_s,
        u"may"_s,
        u"june"_s,
        u"july"_s,
        u"august"_s,
        u"september"_s,
        u"october"_s,
        u"november"_s,
        u"december"_s,
    };
    return s;
}

struct Token {
    QString pre; // leading punctuation (quotes, brackets)
    QString core;
    QString post; // trailing punctuation
    QString lower;
    std::optional<Word> word; // number word
    bool hyphen = false; // joined to the next token by a hyphen ("twenty-five")
};

QList<Token> tokenize(const QString &text)
{
    QList<Token> out;
    const QStringList words = text.split(u' ', Qt::SkipEmptyParts);
    for (const QString &w : words) {
        int a = 0;
        int b = w.size();
        while (a < b && !w[a].isLetterOrNumber()) {
            ++a;
        }
        while (b > a && !w[b - 1].isLetterOrNumber()) {
            --b;
        }
        const QString core = w.mid(a, b - a);
        const QString lower = core.toLower();
        // "twenty-five", "twenty-first" count as two number words
        const QStringList parts = lower.split(u'-');
        const bool tensUnit = parts.size() == 2 && lexicon().contains(parts[0]) && lexicon().contains(parts[1]) && lexicon().value(parts[0]).kind == Kind::Tens
            && !lexicon().value(parts[0]).ordinal && lexicon().value(parts[1]).kind == Kind::Unit && lexicon().value(parts[1]).value > 0;
        if (tensUnit) {
            const QStringList coreParts = core.split(u'-');
            for (int i = 0; i < parts.size(); ++i) {
                Token t{i == 0 ? w.left(a) : QString(), coreParts[i], i + 1 == parts.size() ? w.mid(b) : QString(), parts[i], lexicon().value(parts[i])};
                t.hyphen = i + 1 < parts.size();
                out.append(t);
            }
            continue;
        }
        Token t{w.left(a), core, w.mid(b), lower, {}};
        if (const auto it = lexicon().constFind(lower); it != lexicon().cend()) {
            t.word = *it;
        }
        out.append(t);
    }
    return out;
}

QString digits(qint64 v)
{
    QString s = QString::number(v);
    if (v >= 10000) {
        for (int i = s.size() - 3; i > 0; i -= 3) {
            s.insert(i, u',');
        }
    }
    return s;
}

QString ordinalSuffix(qint64 v)
{
    if (v % 100 >= 11 && v % 100 <= 13) {
        return u"th"_s;
    }
    switch (v % 10) {
    case 1:
        return u"st"_s;
    case 2:
        return u"nd"_s;
    case 3:
        return u"rd"_s;
    default:
        return u"th"_s;
    }
}

struct Number {
    qint64 value = 0;
    int end = 0; // index after the last token
    bool ordinal = false;
    bool single = false; // one word
};

/**
 * Longest cardinal or ordinal number starting at token @p start; tokens must follow each other without
 * punctuation in between. "and" is accepted after "hundred" and the scales ("one hundred and five").
 */
std::optional<Number> parse(const QList<Token> &tok, int start)
{
    std::optional<Number> best;
    qint64 total = 0;
    qint64 group = 0;
    qint64 lastScale = 0;
    std::optional<Kind> prev;
    bool hundredInGroup = false;
    for (int i = start; i < tok.size(); ++i) {
        if (i > start && (!tok[i - 1].post.isEmpty() || !tok[i].pre.isEmpty())) {
            break;
        }
        if (!tok[i].word) {
            break;
        }
        const Word w = *tok[i].word;
        const bool afterBoundary = !prev || *prev == Kind::Hundred || *prev == Kind::Scale || *prev == Kind::And;
        bool ok = false;
        switch (w.kind) {
        case Kind::Unit:
            if (w.value == 0) {
                ok = !prev;
            } else {
                ok = afterBoundary || (*prev == Kind::Tens);
            }
            if (ok) {
                group += w.value;
            }
            break;
        case Kind::Teen:
        case Kind::Tens:
            ok = afterBoundary;
            if (ok) {
                group += w.value;
            }
            break;
        case Kind::Hundred:
            // "nineteen hundred", but after a scale only "two thousand five hundred"
            ok = prev && !hundredInGroup && group > 0 && group < (lastScale == 0 ? 100 : 10)
                && (*prev == Kind::Unit || *prev == Kind::Teen || *prev == Kind::Tens);
            if (ok) {
                group *= 100;
                hundredInGroup = true;
            }
            break;
        case Kind::Scale:
            ok = prev && group > 0 && *prev != Kind::And && (lastScale == 0 || w.value < lastScale);
            if (ok) {
                total += group * w.value;
                group = 0;
                lastScale = w.value;
                hundredInGroup = false;
            }
            break;
        case Kind::And:
            ok = prev && (*prev == Kind::Hundred || *prev == Kind::Scale);
            break;
        }
        if (!ok) {
            break;
        }
        prev = w.kind;
        if (w.kind != Kind::And) {
            best = Number{total + group, i + 1, w.ordinal, i == start};
        }
        if (w.ordinal) {
            break;
        }
    }
    return best;
}

bool isDigitWord(const Token &t)
{
    return (t.word && t.word->kind == Kind::Unit && !t.word->ordinal) || t.lower == u"oh"_s;
}

} // namespace

QString writeNumbersEnglish(const QString &text)
{
    const QList<Token> tok = tokenize(text);
    QStringList out;
    // tokens i and i+1 follow each other without punctuation in between
    auto joined = [&tok](int i) {
        return i + 1 < tok.size() && tok[i].post.isEmpty() && tok[i + 1].pre.isEmpty();
    };
    auto put = [&out](const QString &pre, const QString &body, const QString &post) {
        out.append(pre + body + post);
    };
    // tokens [a, b) unchanged
    auto keep = [&out, &tok](int a, int b) {
        QString s;
        for (int i = a; i < b; ++i) {
            s += tok[i].pre + tok[i].core + tok[i].post;
            if (i + 1 < b) {
                s += tok[i].hyphen ? u'-' : u' ';
            }
        }
        out.append(s);
    };
    // "May" and "March" are months only when capitalised
    auto isMonth = [&tok](int i) {
        return months().contains(tok[i].lower) && ((tok[i].lower != u"may"_s && tok[i].lower != u"march"_s) || tok[i].core[0].isUpper());
    };

    for (int i = 0; i < tok.size(); ++i) {
        const Token &t = tok[i];
        if (!t.word || t.word->kind == Kind::And) {
            keep(i, i + 1);
            continue;
        }
        const bool introduced = i > 0 && joined(i - 1) && introducers().contains(tok[i - 1].lower);
        const bool afterMonth = i > 0 && joined(i - 1) && isMonth(i - 1);

        // three and more single digits: phone numbers, codes ("four oh seven two")
        {
            int j = i;
            while (j < tok.size() && isDigitWord(tok[j]) && (j == i || joined(j - 1))) {
                ++j;
            }
            if (j - i >= 3) {
                QString d;
                for (int k = i; k < j; ++k) {
                    d += tok[k].lower == u"oh"_s ? u"0"_s : QString::number(tok[k].word->value);
                }
                put(t.pre, d, tok[j - 1].post);
                i = j - 1;
                continue;
            }
        }

        const auto n = parse(tok, i);
        if (!n) {
            keep(i, i + 1);
            continue;
        }
        const int last = n->end - 1;

        // years: "nineteen forty", "nineteen forty five", "twenty twenty four", "nineteen oh five", decades "nineteen fifties"
        if (n->single && !n->ordinal && ((n->value >= 11 && n->value <= 19) || n->value == 20) && joined(i)) {
            const int j = i + 1;
            if (tok[j].lower == u"oh"_s && joined(j) && tok[j + 1].word && tok[j + 1].word->kind == Kind::Unit && !tok[j + 1].word->ordinal
                && tok[j + 1].word->value > 0) {
                put(t.pre, QString::number(n->value * 100 + tok[j + 1].word->value), tok[j + 1].post);
                i = j + 1;
                continue;
            }
            static const QHash<QString, int> decades = {{u"twenties"_s, 20},
                                                        {u"thirties"_s, 30},
                                                        {u"forties"_s, 40},
                                                        {u"fifties"_s, 50},
                                                        {u"sixties"_s, 60},
                                                        {u"seventies"_s, 70},
                                                        {u"eighties"_s, 80},
                                                        {u"nineties"_s, 90}};
            if (tok[j].lower == u"hundreds"_s) {
                // "the eighteen hundreds"
                put(t.pre, QString::number(n->value * 100) + u's', tok[j].post);
                i = j;
                continue;
            }
            if (decades.contains(tok[j].lower)) {
                put(t.pre, QString::number(n->value * 100 + decades.value(tok[j].lower)) + u's', tok[j].post);
                i = j;
                continue;
            }
            if (tok[j].word && (tok[j].word->kind == Kind::Teen || tok[j].word->kind == Kind::Tens)) {
                const auto m = parse(tok, j);
                if (m && m->value >= 10 && m->value <= 99 && !m->ordinal) {
                    put(t.pre, QString::number(n->value * 100 + m->value), tok[m->end - 1].post);
                    i = m->end - 1;
                    continue;
                }
            }
        }

        // "one fifty", "two thirty": spoken prices and times, ambiguous
        if (n->single && !n->ordinal && t.word->kind == Kind::Unit && joined(i) && tok[i + 1].word
            && (tok[i + 1].word->kind == Kind::Teen || tok[i + 1].word->kind == Kind::Tens)) {
            const auto m = parse(tok, i + 1);
            keep(i, m ? m->end : i + 2);
            i = (m ? m->end : i + 2) - 1;
            continue;
        }

        // decimals: "three point five", "zero point two five"
        if (!n->ordinal && joined(last) && tok[last + 1].lower == u"point"_s) {
            int j = last + 2;
            QString frac;
            while (j < tok.size() && isDigitWord(tok[j]) && joined(j - 1)) {
                frac += tok[j].lower == u"oh"_s ? u"0"_s : QString::number(tok[j].word->value);
                ++j;
            }
            if (!frac.isEmpty()) {
                put(t.pre, digits(n->value) + u'.' + frac, tok[j - 1].post);
                i = j - 1;
                continue;
            }
        }

        if (n->ordinal) {
            // "the fifteenth of August", "August fifteenth"
            const bool beforeMonth = joined(last) && last + 2 < tok.size() && tok[last + 1].lower == u"of"_s && joined(last + 1) && isMonth(last + 2);
            if (n->value >= 10 || afterMonth || beforeMonth) {
                put(t.pre, QString::number(n->value) + ordinalSuffix(n->value), tok[last].post);
            } else {
                keep(i, n->end);
            }
            i = last;
            continue;
        }

        const bool unitFollows = joined(last) && units().contains(tok[last + 1].lower);
        if (n->value >= 10 || unitFollows || introduced) {
            put(t.pre, digits(n->value), tok[last].post);
        } else {
            keep(i, n->end);
        }
        i = last;
    }
    return out.join(u' ');
}

}
