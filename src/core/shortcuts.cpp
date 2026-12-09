/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "shortcuts.h"

#include <KConfig>
#include <KConfigGroup>

#include <xkbcommon/xkbcommon.h>

namespace core
{

// xkb key codes are evdev codes plus 8
constexpr uint32_t XkbEvdevOffset = 8;

ShortcutKeys::~ShortcutKeys()
{
    if (m_keymap) {
        xkb_keymap_unref(m_keymap);
    }
    if (m_context) {
        xkb_context_unref(m_context);
    }
}

bool ShortcutKeys::load()
{
    if (!m_context) {
        m_context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        if (!m_context) {
            return false;
        }
    }
    if (m_keymap) {
        xkb_keymap_unref(m_keymap);
        m_keymap = nullptr;
    }
    const KConfig config(QStringLiteral("kxkbrc"), KConfig::NoGlobals);
    const KConfigGroup layout = config.group(QStringLiteral("Layout"));
    const QByteArray layouts = layout.readEntry("LayoutList", QString()).section(QLatin1Char(','), 0, 0).toLatin1();
    const QByteArray variants = layout.readEntry("VariantList", QString()).section(QLatin1Char(','), 0, 0).toLatin1();
    const QByteArray model = layout.readEntry("Model", QString()).toLatin1();
    const QByteArray options = layout.readEntry("Options", QString()).toLatin1();
    xkb_rule_names names{};
    names.rules = "evdev";
    names.model = model.isEmpty() ? "pc105" : model.constData();
    names.layout = layouts.isEmpty() ? "us" : layouts.constData();
    names.variant = layouts.isEmpty() ? "" : variants.constData();
    names.options = options.constData();
    m_keymap = xkb_keymap_new_from_names(m_context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    return m_keymap != nullptr;
}

std::optional<ShortcutKeys::Key> ShortcutKeys::find(uint32_t keysym, bool reload)
{
    if ((reload || !m_keymap) && !load()) {
        return std::nullopt;
    }
    const xkb_keycode_t min = xkb_keymap_min_keycode(m_keymap);
    const xkb_keycode_t max = xkb_keymap_max_keycode(m_keymap);
    for (int level = 0; level < 2; ++level) {
        for (xkb_keycode_t code = min; code <= max; ++code) {
            const xkb_keysym_t *syms = nullptr;
            const int n = xkb_keymap_key_get_syms_by_level(m_keymap, code, 0, level, &syms);
            for (int i = 0; i < n; ++i) {
                if (syms[i] == keysym && code >= XkbEvdevOffset) {
                    return Key{code - XkbEvdevOffset, level == 1};
                }
            }
        }
    }
    return std::nullopt;
}

uint32_t ShortcutKeys::controlMask()
{
    if (!m_keymap && !load()) {
        return 0;
    }
    const xkb_mod_index_t i = xkb_keymap_mod_get_index(m_keymap, XKB_MOD_NAME_CTRL);
    return i == XKB_MOD_INVALID ? 0 : 1u << i;
}

uint32_t ShortcutKeys::shiftMask()
{
    if (!m_keymap && !load()) {
        return 0;
    }
    const xkb_mod_index_t i = xkb_keymap_mod_get_index(m_keymap, XKB_MOD_NAME_SHIFT);
    return i == XKB_MOD_INVALID ? 0 : 1u << i;
}

} // namespace core
