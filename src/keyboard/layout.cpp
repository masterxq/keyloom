/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "layout.h"

#include <QHash>
#include <QLocale>

namespace keyboard
{

using Variant = core::FieldProfile::Variant;

double Row::width() const
{
    double w = 0;
    for (const Key &k : keys) {
        w += k.width;
    }
    return w;
}

QStringList languages()
{
    return {QStringLiteral("de"), QStringLiteral("en")};
}

QString languageName(const QString &language)
{
    QString name = QLocale(language).nativeLanguageName();
    if (name.isEmpty()) {
        return language;
    }
    name[0] = name[0].toUpper();
    return name;
}

namespace
{

// Long press: digits on the top letter row, then accented forms
const QHash<QString, QStringList> &alternativesOf(const QString &language)
{
    static const QHash<QString, QStringList> common = {
        {QStringLiteral("q"), {QStringLiteral("1")}},
        {QStringLiteral("w"), {QStringLiteral("2")}},
        {QStringLiteral("e"), {QStringLiteral("3"), QStringLiteral("é"), QStringLiteral("è"), QStringLiteral("ê"), QStringLiteral("ë"), QStringLiteral("€")}},
        {QStringLiteral("r"), {QStringLiteral("4")}},
        {QStringLiteral("t"), {QStringLiteral("5")}},
        {QStringLiteral("y"), {QStringLiteral("ý"), QStringLiteral("ÿ")}},
        {QStringLiteral("z"), {QStringLiteral("ž"), QStringLiteral("ź"), QStringLiteral("ż")}},
        {QStringLiteral("u"), {QStringLiteral("7"), QStringLiteral("ü"), QStringLiteral("ú"), QStringLiteral("ù"), QStringLiteral("û")}},
        {QStringLiteral("i"), {QStringLiteral("8"), QStringLiteral("í"), QStringLiteral("ì"), QStringLiteral("î"), QStringLiteral("ï")}},
        {QStringLiteral("o"),
         {QStringLiteral("9"), QStringLiteral("ö"), QStringLiteral("ó"), QStringLiteral("ò"), QStringLiteral("ô"), QStringLiteral("ø"), QStringLiteral("œ")}},
        {QStringLiteral("p"), {QStringLiteral("0")}},
        {QStringLiteral("a"), {QStringLiteral("ä"), QStringLiteral("à"), QStringLiteral("á"), QStringLiteral("â"), QStringLiteral("å"), QStringLiteral("æ")}},
        {QStringLiteral("s"), {QStringLiteral("ß"), QStringLiteral("ś"), QStringLiteral("š")}},
        {QStringLiteral("c"), {QStringLiteral("ç"), QStringLiteral("ć"), QStringLiteral("č")}},
        {QStringLiteral("n"), {QStringLiteral("ñ"), QStringLiteral("ń")}},
        {QStringLiteral("l"), {QStringLiteral("ł")}},
        {QStringLiteral("."),
         {QStringLiteral(","), QStringLiteral("?"), QStringLiteral("!"), QStringLiteral(":"), QStringLiteral(";"), QStringLiteral("…"), QStringLiteral("-")}},
        {QStringLiteral(","), {QStringLiteral(";"), QStringLiteral("'"), QStringLiteral("\""), QStringLiteral("-")}},
        {QStringLiteral("@"), {QStringLiteral("."), QStringLiteral("-"), QStringLiteral("_")}},
        {QStringLiteral("/"), {QStringLiteral(":"), QStringLiteral("-"), QStringLiteral("_"), QStringLiteral("?"), QStringLiteral("=")}},
        {QStringLiteral("-"), {QStringLiteral("–"), QStringLiteral("—"), QStringLiteral("_")}},
        {QStringLiteral("€"), {QStringLiteral("$"), QStringLiteral("£"), QStringLiteral("¥"), QStringLiteral("¢")}},
        {QStringLiteral("$"), {QStringLiteral("€"), QStringLiteral("£"), QStringLiteral("¥"), QStringLiteral("¢")}},
        {QStringLiteral("\""), {QStringLiteral("„"), QStringLiteral("“"), QStringLiteral("”"), QStringLiteral("«"), QStringLiteral("»")}},
        {QStringLiteral("'"), {QStringLiteral("‚"), QStringLiteral("‘"), QStringLiteral("’"), QStringLiteral("‹"), QStringLiteral("›")}},
        {QStringLiteral("?"), {QStringLiteral("¿")}},
        {QStringLiteral("!"), {QStringLiteral("¡")}},
    };
    static const QHash<QString, QStringList> german = [] {
        QHash<QString, QStringList> h = common;
        h[QStringLiteral("z")] = {QStringLiteral("6"), QStringLiteral("ž"), QStringLiteral("ź"), QStringLiteral("ż")};
        return h;
    }();
    static const QHash<QString, QStringList> english = [] {
        QHash<QString, QStringList> h = common;
        h[QStringLiteral("y")] = {QStringLiteral("6"), QStringLiteral("ý"), QStringLiteral("ÿ")};
        return h;
    }();
    return language == QLatin1String("de") ? german : english;
}

Key ch(const QString &text, const QString &language, double width = 1)
{
    Key k;
    k.text = text;
    k.width = width;
    k.alternatives = alternativesOf(language).value(text);
    return k;
}

Key special(Action action, double width, const QString &label = QString())
{
    Key k;
    k.action = action;
    k.width = width;
    k.label = label;
    return k;
}

Row chars(const QString &keys, const QString &language)
{
    Row r;
    for (const QString &c : keys.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        r.keys.append(ch(c, language));
    }
    return r;
}

Row bottomRow(double units, const QString &left, const QString &right, Action pageAction, const QString &pageLabel, const QString &language)
{
    // Page switch, two punctuation keys around a wide space bar, enter
    Row r;
    r.keys.append(special(pageAction, 1.5, pageLabel));
    r.keys.append(ch(left, language));
    r.keys.append(special(Action::Space, units - 5));
    r.keys.append(ch(right, language));
    r.keys.append(special(Action::Enter, 1.5));
    return r;
}

Layout letters(const QString &language, Variant variant)
{
    Layout l;
    l.letters = true;
    const bool de = language == QLatin1String("de");
    l.units = de ? 11 : 10;
    if (de) {
        l.rows.append(chars(QStringLiteral("q w e r t z u i o p ü"), language));
        l.rows.append(chars(QStringLiteral("a s d f g h j k l ö ä"), language));
        Row r3 = chars(QStringLiteral("y x c v b n m"), language);
        r3.keys.prepend(special(Action::Shift, 2));
        r3.keys.append(special(Action::Backspace, 2));
        l.rows.append(r3);
    } else {
        l.rows.append(chars(QStringLiteral("q w e r t y u i o p"), language));
        l.rows.append(chars(QStringLiteral("a s d f g h j k l"), language));
        Row r3 = chars(QStringLiteral("z x c v b n m"), language);
        r3.keys.prepend(special(Action::Shift, 1.5));
        r3.keys.append(special(Action::Backspace, 1.5));
        l.rows.append(r3);
    }
    QString left = QStringLiteral(",");
    if (variant == Variant::Email) {
        left = QStringLiteral("@");
    } else if (variant == Variant::Url) {
        left = QStringLiteral("/");
    }
    l.rows.append(bottomRow(l.units, left, QStringLiteral("."), Action::Symbols, QStringLiteral("?123"), language));
    return l;
}

Layout symbols(const QString &language, Page page)
{
    Layout l;
    l.units = 10;
    if (page == Page::Symbols) {
        l.rows.append(chars(QStringLiteral("1 2 3 4 5 6 7 8 9 0"), language));
        l.rows.append(chars(language == QLatin1String("de") ? QStringLiteral("@ # € _ & - + ( ) /") : QStringLiteral("@ # $ _ & - + ( ) /"), language));
        Row r3 = chars(QStringLiteral("* \" ' : ; ! ?"), language);
        r3.keys.prepend(special(Action::SymbolsMore, 1.5, QStringLiteral("=\\<")));
        r3.keys.append(special(Action::Backspace, 1.5));
        l.rows.append(r3);
        l.rows.append(bottomRow(l.units, QStringLiteral(","), QStringLiteral("."), Action::Letters, QStringLiteral("ABC"), language));
    } else {
        l.rows.append(chars(QStringLiteral("~ ` | • √ π ÷ × ¶ ∆"), language));
        l.rows.append(chars(QStringLiteral("£ ¥ $ ¢ ^ ° = { } \\"), language));
        Row r3 = chars(QStringLiteral("% © ® ™ ✓ [ ]"), language);
        r3.keys.prepend(special(Action::Symbols, 1.5, QStringLiteral("?123")));
        r3.keys.append(special(Action::Backspace, 1.5));
        l.rows.append(r3);
        l.rows.append(bottomRow(l.units, QStringLiteral("<"), QStringLiteral(">"), Action::Letters, QStringLiteral("ABC"), language));
    }
    return l;
}

Layout numberPad(const QString &language)
{
    Layout l;
    l.units = 4;
    l.rows.append(chars(QStringLiteral("1 2 3 -"), language));
    l.rows.last().keys.last().alternatives = {QStringLiteral("+"), QStringLiteral("/"), QStringLiteral("*")};
    l.rows.append(chars(QStringLiteral("4 5 6 ,"), language));
    Row r3 = chars(QStringLiteral("7 8 9"), language);
    r3.keys.append(special(Action::Backspace, 1));
    l.rows.append(r3);
    Row r4;
    r4.keys.append(special(Action::Symbols, 1, QStringLiteral("?123")));
    r4.keys.append(ch(QStringLiteral("0"), language));
    Key dot = ch(QStringLiteral("."), language);
    dot.alternatives = {QStringLiteral(":"), QStringLiteral("/"), QStringLiteral(" ")};
    r4.keys.append(dot);
    r4.keys.append(special(Action::Enter, 1));
    l.rows.append(r4);
    return l;
}

Layout phonePad(const QString &language)
{
    Layout l;
    l.units = 4;
    l.rows.append(chars(QStringLiteral("1 2 3 +"), language));
    l.rows.last().keys.last().alternatives = {QStringLiteral("("), QStringLiteral(")"), QStringLiteral("-"), QStringLiteral("/"), QStringLiteral(".")};
    Row r2 = chars(QStringLiteral("4 5 6"), language);
    r2.keys.append(special(Action::Space, 1));
    l.rows.append(r2);
    Row r3 = chars(QStringLiteral("7 8 9"), language);
    r3.keys.append(special(Action::Backspace, 1));
    l.rows.append(r3);
    Row r4 = chars(QStringLiteral("* 0 #"), language);
    r4.keys.append(special(Action::Enter, 1));
    l.rows.append(r4);
    return l;
}

} // namespace

Layout layoutFor(const QString &language, Variant variant, Page page)
{
    if (page != Page::Letters) {
        return symbols(language, page);
    }
    switch (variant) {
    case Variant::Number:
        return numberPad(language);
    case Variant::Phone:
        return phonePad(language);
    default:
        return letters(language, variant);
    }
}

} // namespace keyboard
