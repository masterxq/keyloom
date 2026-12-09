/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include "textmirror.h"

#include <cstdint>

namespace core
{

/// content_hint of zwp_input_method_context_v1 (text-input-unstable-v1)
namespace hint
{
constexpr uint32_t AutoCompletion = 0x1;
constexpr uint32_t AutoCorrection = 0x2;
constexpr uint32_t AutoCapitalization = 0x4;
constexpr uint32_t Lowercase = 0x8;
constexpr uint32_t Uppercase = 0x10;
constexpr uint32_t Titlecase = 0x20;
constexpr uint32_t HiddenText = 0x40;
constexpr uint32_t SensitiveData = 0x80;
constexpr uint32_t Latin = 0x100;
constexpr uint32_t Multiline = 0x200;
/// The three behaviour bits; a field that sets none of them did not say what it wants
constexpr uint32_t Behaviour = AutoCompletion | AutoCorrection | AutoCapitalization;
}

/// content_purpose of zwp_input_method_context_v1
namespace purpose
{
constexpr uint32_t Normal = 0;
constexpr uint32_t Alpha = 1;
constexpr uint32_t Digits = 2;
constexpr uint32_t Number = 3;
constexpr uint32_t Phone = 4;
constexpr uint32_t Url = 5;
constexpr uint32_t Email = 6;
constexpr uint32_t Name = 7;
constexpr uint32_t Password = 8;
constexpr uint32_t Date = 9;
constexpr uint32_t Time = 10;
constexpr uint32_t Datetime = 11;
constexpr uint32_t Terminal = 12;
}

/**
 * What a field allows, from its content type and from whether it reports its text.
 *
 * A field without any of the behaviour hints is taken as a normal text field when it reports its text
 * (browsers send hint 0 for ordinary fields) and as a terminal when it does not.
 */
struct FieldProfile {
    enum class Variant {
        Text,
        Email,
        Url,
        Number,
        Phone,
    };
    enum class Caps {
        None,
        Sentences,
        Words,
        All,
    };

    Variant variant = Variant::Text;
    Caps caps = Caps::Sentences;
    bool secret = false; ///< password and other text that must not leave the field
    bool terminal = false; ///< terminal or a field that does not report its text
    bool predict = true; ///< word suggestions
    bool learn = true; ///< learning from typed text
    bool autoCorrect = true;
    bool multiline = false;
    bool shortcuts = false; ///< key combinations (select all, undo) may be sent

    static FieldProfile from(uint32_t hints, uint32_t purpose, TextMirror::EchoMode echo)
    {
        FieldProfile p;
        const bool blind = echo == TextMirror::EchoMode::Blind;
        const bool unspecified = (hints & hint::Behaviour) == 0;
        p.multiline = hints & hint::Multiline;
        p.secret = (hints & (hint::HiddenText | hint::SensitiveData)) || purpose == purpose::Password;
        p.terminal = purpose == purpose::Terminal || blind;

        switch (purpose) {
        case purpose::Email:
            p.variant = Variant::Email;
            break;
        case purpose::Url:
            p.variant = Variant::Url;
            break;
        case purpose::Digits:
        case purpose::Number:
        case purpose::Date:
        case purpose::Time:
        case purpose::Datetime:
            p.variant = Variant::Number;
            break;
        case purpose::Phone:
            p.variant = Variant::Phone;
            break;
        default:
            p.variant = Variant::Text;
            break;
        }

        const bool textual =
            p.variant == Variant::Text && !p.secret && !p.terminal && (purpose == purpose::Normal || purpose == purpose::Alpha || purpose == purpose::Name);
        p.predict = textual && ((hints & hint::AutoCompletion) || unspecified);
        p.autoCorrect = p.predict && ((hints & hint::AutoCorrection) || unspecified);
        p.learn = p.predict && purpose != purpose::Name;

        if (hints & hint::Uppercase) {
            p.caps = Caps::All;
        } else if (!textual || (hints & hint::Lowercase)) {
            p.caps = Caps::None;
        } else if (hints & hint::Titlecase || purpose == purpose::Name) {
            p.caps = Caps::Words;
        } else if ((hints & hint::AutoCapitalization) || unspecified) {
            p.caps = Caps::Sentences;
        } else {
            p.caps = Caps::None;
        }

        p.shortcuts = echo == TextMirror::EchoMode::Echoing && !p.terminal;
        return p;
    }
};

} // namespace core
