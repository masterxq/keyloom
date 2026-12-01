/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QString>

namespace speech
{

/**
 * Writes German number words of recognised text as digits where written German uses digits
 * (inverse text normalisation). The recogniser spells every number out
 * ("neunzehnhundertvierzig", "am fünfzehnten August", "drei Komma fünf Prozent").
 *
 * Digits are written for
 * - cardinal numbers from 13 on, except "hundert" and "tausend" on their own,
 * - any cardinal number before a unit or currency ("fünf Euro", "zwei Kilometer") or after a
 *   word that introduces a number ("Seite vier", "Gleis zwei"),
 * - times ("vierzehn Uhr dreißig" -> "14:30 Uhr", "acht Uhr" -> "8 Uhr"),
 * - decimal numbers ("drei Komma fünf" -> "3,5"),
 * - three and more single digits in a row (phone numbers, codes),
 * - ordinal numbers from 13 on and before a month ("am dritten Mai" -> "am 3. Mai"),
 * - decades ("in den achtziger Jahren" -> "in den 80er Jahren").
 * Numbers up to twelve stay words otherwise, as do the articles "ein", "eine", ...
 * Numbers from 10 000 on get a dot every three digits.
 */
QString writeNumbers(const QString &text);

}
