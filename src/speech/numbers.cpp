/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "numbers.h"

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
    Zero,
    One, // "eins": alone or at the end ("hunderteins")
    Ein, // "ein": before "und", "hundert" or "tausend"
    Unit,
    Teen,
    Tens,
    Hundred,
    Thousand,
    And,
};

struct Morpheme {
    QString text;
    Kind kind;
    int value;
};

const QList<Morpheme> &lexicon()
{
    static const QList<Morpheme> l = {
        {u"null"_s, Kind::Zero, 0},      {u"eins"_s, Kind::One, 1},          {u"ein"_s, Kind::Ein, 1},
        {u"zwei"_s, Kind::Unit, 2},      {u"zwo"_s, Kind::Unit, 2},          {u"drei"_s, Kind::Unit, 3},
        {u"vier"_s, Kind::Unit, 4},      {u"fünf"_s, Kind::Unit, 5},         {u"sechs"_s, Kind::Unit, 6},
        {u"sieben"_s, Kind::Unit, 7},    {u"acht"_s, Kind::Unit, 8},         {u"neun"_s, Kind::Unit, 9},
        {u"zehn"_s, Kind::Teen, 10},     {u"elf"_s, Kind::Teen, 11},         {u"zwölf"_s, Kind::Teen, 12},
        {u"dreizehn"_s, Kind::Teen, 13}, {u"vierzehn"_s, Kind::Teen, 14},    {u"fünfzehn"_s, Kind::Teen, 15},
        {u"sechzehn"_s, Kind::Teen, 16}, {u"siebzehn"_s, Kind::Teen, 17},    {u"achtzehn"_s, Kind::Teen, 18},
        {u"neunzehn"_s, Kind::Teen, 19}, {u"zwanzig"_s, Kind::Tens, 20},     {u"dreißig"_s, Kind::Tens, 30},
        {u"dreissig"_s, Kind::Tens, 30}, {u"vierzig"_s, Kind::Tens, 40},     {u"fünfzig"_s, Kind::Tens, 50},
        {u"sechzig"_s, Kind::Tens, 60},  {u"siebzig"_s, Kind::Tens, 70},     {u"achtzig"_s, Kind::Tens, 80},
        {u"neunzig"_s, Kind::Tens, 90},  {u"hundert"_s, Kind::Hundred, 100}, {u"tausend"_s, Kind::Thousand, 1000},
        {u"und"_s, Kind::And, 0},
    };
    return l;
}

/// Value of a sequence of morphemes, or nothing if it is not a well formed German number.
std::optional<qint64> evaluate(const QList<const Morpheme *> &morphemes)
{
    // "hundertunddrei", "tausendundeins": an "und" right after a multiplier changes nothing
    QList<const Morpheme *> m;
    for (int i = 0; i < morphemes.size(); ++i) {
        const Kind k = morphemes[i]->kind;
        if (k == Kind::And && i > 0 && (morphemes[i - 1]->kind == Kind::Hundred || morphemes[i - 1]->kind == Kind::Thousand)) {
            if (i + 1 == morphemes.size() || morphemes[i + 1]->kind == Kind::And || morphemes[i + 1]->kind == Kind::Hundred
                || morphemes[i + 1]->kind == Kind::Thousand) {
                return std::nullopt;
            }
            continue;
        }
        m.append(morphemes[i]);
    }
    qint64 thousands = 0;
    qint64 group = 0; // below the thousands
    bool hundredSeen = false;
    bool thousandSeen = false;
    bool largeHundred = false; // "neunzehnhundert": no "tausend" may follow
    for (int i = 0; i < m.size(); ++i) {
        const Kind k = m[i]->kind;
        const Kind prev = i > 0 ? m[i - 1]->kind : Kind::Hundred; // start behaves like after a multiplier
        const bool atStart = i == 0;
        const bool last = i == m.size() - 1;
        const std::optional<Kind> next = last ? std::nullopt : std::optional<Kind>(m[i + 1]->kind);
        const bool afterBoundary = atStart || prev == Kind::Hundred || prev == Kind::Thousand;
        switch (k) {
        case Kind::Zero:
            if (m.size() != 1) {
                return std::nullopt;
            }
            break;
        case Kind::One:
            if (!last || !afterBoundary) {
                return std::nullopt;
            }
            group += 1;
            break;
        case Kind::Ein:
            if (last || !afterBoundary || (*next != Kind::And && *next != Kind::Hundred && *next != Kind::Thousand)) {
                return std::nullopt;
            }
            group += 1;
            break;
        case Kind::Unit:
        case Kind::Teen:
            if (!afterBoundary) {
                return std::nullopt;
            }
            if (next && *next != Kind::Hundred && *next != Kind::Thousand && !(k == Kind::Unit && *next == Kind::And)) {
                return std::nullopt;
            }
            group += m[i]->value;
            break;
        case Kind::Tens:
            if (!afterBoundary && prev != Kind::And) {
                return std::nullopt;
            }
            if (next && *next != Kind::Hundred && *next != Kind::Thousand) {
                return std::nullopt;
            }
            group += m[i]->value;
            break;
        case Kind::And:
            if (atStart || last || (prev != Kind::Unit && prev != Kind::Ein) || *next != Kind::Tens) {
                return std::nullopt;
            }
            break;
        case Kind::Hundred: {
            if (hundredSeen) {
                return std::nullopt;
            }
            const qint64 factor = group == 0 ? 1 : group;
            if (factor > 99 || (thousandSeen && factor > 9)) {
                return std::nullopt;
            }
            largeHundred = factor > 9;
            group = factor * 100;
            hundredSeen = true;
            break;
        }
        case Kind::Thousand:
            if (thousandSeen || largeHundred) {
                return std::nullopt;
            }
            thousands = (group == 0 ? 1 : group) * 1000;
            group = 0;
            hundredSeen = false;
            thousandSeen = true;
            break;
        }
    }
    return thousands + group;
}

bool segment(const QString &w, int pos, QList<const Morpheme *> &path, qint64 &value)
{
    if (pos == w.size()) {
        if (const auto v = evaluate(path)) {
            value = *v;
            return true;
        }
        return false;
    }
    for (const Morpheme &m : lexicon()) {
        if (QStringView(w).mid(pos).startsWith(m.text)) {
            path.append(&m);
            if (segment(w, pos + m.text.size(), path, value)) {
                return true;
            }
            path.removeLast();
        }
    }
    return false;
}

/// Cardinal number written as one word ("neunzehnhundertvierzig"), lower case.
std::optional<qint64> cardinal(const QString &w)
{
    if (w.isEmpty() || w.size() > 60) {
        return std::nullopt;
    }
    QList<const Morpheme *> path;
    qint64 value = 0;
    if (segment(w, 0, path, value)) {
        return value;
    }
    return std::nullopt;
}

/// Ordinal number ("fünfzehnten", "dritte", "hundertste"), lower case.
std::optional<qint64> ordinal(const QString &w)
{
    static const QStringList suffixes = {u"sten"_s, u"ster"_s, u"stes"_s, u"stem"_s, u"ste"_s, u"ten"_s, u"ter"_s, u"tes"_s, u"tem"_s, u"te"_s};
    for (const QString &s : suffixes) {
        if (!w.endsWith(s) || w.size() <= s.size()) {
            continue;
        }
        QString stem = w.chopped(s.size());
        // irregular forms: erste, dritte, siebte, achte
        if (stem == u"er"_s || stem.endsWith(u"hunderter"_s) || stem.endsWith(u"tausender"_s)) {
            stem.chop(2);
            stem += u"eins"_s;
        } else if (stem.endsWith(u"drit"_s)) {
            stem.chop(4);
            stem += u"drei"_s;
        } else if (stem.endsWith(u"sieb"_s) && !stem.endsWith(u"siebzig"_s)) {
            stem += u"en"_s;
        } else if (stem.endsWith(u"ach"_s)) {
            stem += u"t"_s;
        }
        if (const auto v = cardinal(stem)) {
            return v;
        }
    }
    return std::nullopt;
}

struct Token {
    QString pre; // leading punctuation (quotes, brackets)
    QString core;
    QString post; // trailing punctuation
    QString lower;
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
        Token t{w.left(a), w.mid(a, b - a), w.mid(b), {}};
        t.lower = t.core.toLower();
        out.append(t);
    }
    return out;
}

QString digits(qint64 v)
{
    QString s = QString::number(v);
    if (v >= 10000) {
        for (int i = s.size() - 3; i > 0; i -= 3) {
            s.insert(i, u'.');
        }
    }
    return s;
}

const QSet<QString> &units()
{
    static const QSet<QString> s = {
        u"prozent"_s,
        u"promille"_s,
        u"prozentpunkte"_s,
        u"euro"_s,
        u"cent"_s,
        u"dollar"_s,
        u"franken"_s,
        u"pfund"_s,
        u"grad"_s,
        u"kelvin"_s,
        u"kilometer"_s,
        u"kilometern"_s,
        u"meter"_s,
        u"metern"_s,
        u"zentimeter"_s,
        u"zentimetern"_s,
        u"millimeter"_s,
        u"millimetern"_s,
        u"kilo"_s,
        u"kilogramm"_s,
        u"gramm"_s,
        u"milligramm"_s,
        u"tonne"_s,
        u"tonnen"_s,
        u"liter"_s,
        u"litern"_s,
        u"milliliter"_s,
        u"hektar"_s,
        u"quadratmeter"_s,
        u"kubikmeter"_s,
        u"volt"_s,
        u"watt"_s,
        u"kilowatt"_s,
        u"kilowattstunden"_s,
        u"kilowattstunde"_s,
        u"ampere"_s,
        u"hertz"_s,
        u"megahertz"_s,
        u"gigahertz"_s,
        u"kilobyte"_s,
        u"megabyte"_s,
        u"gigabyte"_s,
        u"terabyte"_s,
        u"bit"_s,
        u"byte"_s,
        u"km"_s,
        u"kg"_s,
        u"cm"_s,
        u"mm"_s,
        u"kmh"_s,
        u"stundenkilometer"_s,
    };
    return s;
}

/// Words after which a number is written in digits ("Seite vier", "Gleis zwei").
const QSet<QString> &introducers()
{
    static const QSet<QString> s = {
        u"seite"_s,  u"seiten"_s,    u"nummer"_s,   u"nr"_s,      u"kapitel"_s,   u"gleis"_s,      u"linie"_s,        u"bus"_s,
        u"zimmer"_s, u"paragraph"_s, u"paragraf"_s, u"absatz"_s,  u"artikel"_s,   u"version"_s,    u"folge"_s,        u"staffel"_s,
        u"band"_s,   u"level"_s,     u"platz"_s,    u"tabelle"_s, u"abbildung"_s, u"hausnummer"_s, u"postleitzahl"_s,
    };
    return s;
}

const QSet<QString> &months()
{
    static const QSet<QString> s = {
        u"januar"_s,
        u"jänner"_s,
        u"februar"_s,
        u"feber"_s,
        u"märz"_s,
        u"april"_s,
        u"mai"_s,
        u"juni"_s,
        u"juli"_s,
        u"august"_s,
        u"september"_s,
        u"oktober"_s,
        u"november"_s,
        u"dezember"_s,
    };
    return s;
}

/// Cardinal value of a token; the article forms of "ein" are no numbers.
std::optional<qint64> tokenCardinal(const Token &t)
{
    if (t.core.isEmpty() || !t.core[0].isLetter()) {
        return std::nullopt;
    }
    return cardinal(t.lower);
}

bool bare(const Token &t)
{
    return t.lower == u"hundert"_s || t.lower == u"tausend"_s || t.lower == u"einhundert"_s || t.lower == u"eintausend"_s;
}

} // namespace

QString writeNumbers(const QString &text)
{
    const QList<Token> tok = tokenize(text);
    QStringList out;
    // tokens i and i+1 are adjacent without punctuation in between
    auto joined = [&tok](int i) {
        return i + 1 < tok.size() && tok[i].post.isEmpty() && tok[i + 1].pre.isEmpty();
    };
    auto put = [&out](const QString &pre, const QString &body, const QString &post) {
        out.append(pre + body + post);
    };

    for (int i = 0; i < tok.size(); ++i) {
        const Token &t = tok[i];
        // "die Nummer eins" is a phrase, not a number
        const bool introduced =
            i > 0 && joined(i - 1) && introducers().contains(tok[i - 1].lower) && !(tok[i - 1].lower == u"nummer"_s && t.lower == u"eins"_s);

        // times: "vierzehn Uhr dreißig", "ein Uhr"
        if (joined(i) && tok[i + 1].lower == u"uhr"_s) {
            std::optional<qint64> h = t.lower == u"ein"_s ? std::optional<qint64>(1) : tokenCardinal(t);
            if (h && *h <= 24) {
                if (joined(i + 1) && i + 2 < tok.size()) {
                    const auto m = tokenCardinal(tok[i + 2]);
                    if (m && *m <= 59) {
                        put(t.pre, u"%1:%2 "_s.arg(*h).arg(*m, 2, 10, QLatin1Char('0')) + tok[i + 1].core, tok[i + 2].post);
                        i += 2;
                        continue;
                    }
                }
                put(t.pre, QString::number(*h) + u' ' + tok[i + 1].core, tok[i + 1].post);
                i += 1;
                continue;
            }
        }

        if (auto v = tokenCardinal(t)) {
            int last = i;
            qint64 value = *v;
            bool isBare = bare(t);
            // "zweitausend zwei", "neunzehnhundert vierzig"
            while (joined(last)) {
                const auto w = tokenCardinal(tok[last + 1]);
                if (!w || !((value >= 1000 && value % 1000 == 0 && *w < 1000) || (value >= 100 && value % 100 == 0 && *w < 100 && value % 1000 != 0))) {
                    break;
                }
                value += *w;
                ++last;
                isBare = false;
            }
            // three and more single digits: phone numbers, codes
            if (last == i && value <= 9) {
                int end = i;
                while (joined(end)) {
                    const auto w = tokenCardinal(tok[end + 1]);
                    if (!w || *w > 9) {
                        break;
                    }
                    ++end;
                }
                if (end - i >= 2) {
                    QString s;
                    for (int k = i; k <= end; ++k) {
                        s += QString::number(*tokenCardinal(tok[k]));
                    }
                    put(t.pre, s, tok[end].post);
                    i = end;
                    continue;
                }
            }
            // decimals: "drei Komma fünf", "null Komma null fünf"
            if (joined(last) && tok[last + 1].lower == u"komma"_s && joined(last + 1)) {
                QString fraction;
                int k = last + 2;
                if (const auto f = tokenCardinal(tok[k])) {
                    fraction = QString::number(*f);
                    if (*f <= 9) {
                        while (joined(k)) {
                            const auto g = tokenCardinal(tok[k + 1]);
                            if (!g || *g > 9) {
                                break;
                            }
                            fraction += QString::number(*g);
                            ++k;
                        }
                    }
                    put(t.pre, digits(value) + u',' + fraction, tok[k].post);
                    i = k;
                    continue;
                }
            }
            const bool unit = joined(last) && units().contains(tok[last + 1].lower);
            if ((value >= 13 && !isBare) || unit || introduced) {
                put(t.pre, digits(value), tok[last].post);
                i = last;
                continue;
            }
            put(t.pre, t.core, t.post);
            continue;
        }

        if (const auto o = ordinal(t.lower)) {
            const bool month = joined(i) && months().contains(tok[i + 1].lower);
            if (*o >= 13 || month) {
                put(t.pre, digits(*o), t.post.startsWith(u'.') ? t.post : u'.' + t.post);
                continue;
            }
        }

        // decades: "achtziger", "Neunzigern", "neunzehnhundertsechziger"
        QString decade;
        for (const QString &s : {u"ern"_s, u"ers"_s, u"er"_s}) {
            if (t.lower.endsWith(s) && t.lower.size() > s.size()) {
                const auto v = cardinal(t.lower.chopped(s.size()));
                if (v && *v % 10 == 0 && ((*v >= 20 && *v < 100) || (*v >= 1100 && *v < 10000))) {
                    decade = QString::number(*v) + s;
                }
                break;
            }
        }
        put(t.pre, decade.isEmpty() ? t.core : decade, t.post);
    }
    return out.join(u' ');
}

}
