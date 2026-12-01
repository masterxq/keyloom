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

/**
 * Writes English number words of recognised text as digits where written English uses digits.
 *
 * Digits are written for
 * - cardinal numbers from 10 on ("twenty five" -> "25", "ten thousand" -> "10,000"), except
 *   "hundred" and "thousand" without a number before them,
 * - any cardinal number before a unit or currency ("five percent", "two kilometres") or after a word
 *   that introduces a number ("page four", "platform two"),
 * - years and decades ("nineteen forty" -> "1940", "nineteen oh five" -> "1905", "nineteen fifties" -> "1950s",
 *   "the eighteen hundreds" -> "the 1800s"),
 * - decimal numbers ("three point five" -> "3.5"),
 * - three and more single digits in a row (phone numbers, codes),
 * - ordinal numbers from 10 on and next to a month ("August fifth" -> "August 5th").
 * Numbers below ten stay words otherwise; "one fifty", "two thirty" (prices, times) stay words.
 * Numbers from 10,000 on get a comma every three digits.
 */
QString writeNumbersEnglish(const QString &text);
}
