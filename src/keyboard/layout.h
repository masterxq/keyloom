/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include "core/fieldprofile.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace keyboard
{

enum class Action {
    Char, ///< commits text
    Shift,
    Backspace,
    Enter,
    Space,
    Symbols, ///< first symbol page
    SymbolsMore, ///< second symbol page
    Letters, ///< back to the letters (or the number pad)
};

struct Key {
    Action action = Action::Char;
    QString text; ///< committed text (Char), lower case for letters
    double width = 1; ///< in key units
    QStringList alternatives; ///< long press, in display order
    QString label; ///< shown instead of text when set
};

struct Row {
    QList<Key> keys;
    double width() const;
};

struct Layout {
    QList<Row> rows;
    double units = 10; ///< width of the widest row
    bool letters = false; ///< letter keys follow shift
};

enum class Page {
    Letters,
    Symbols,
    SymbolsMore,
};

/// Languages with a key arrangement (ISO 639-1)
QStringList languages();
/// Native name of a language, capitalised ("Deutsch")
QString languageName(const QString &language);

Layout layoutFor(const QString &language, core::FieldProfile::Variant variant, Page page);

} // namespace keyboard
