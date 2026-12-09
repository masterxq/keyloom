/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <cstdint>
#include <optional>

struct xkb_context;
struct xkb_keymap;

namespace core
{

/**
 * Key codes for key combinations. Raw keys sent by the input method are interpreted by the client with the
 * keymap of the compositor, so the code of a letter depends on the layout ("z" is a different key in QWERTZ).
 * The keymap is compiled from the layout settings of Plasma (kxkbrc) like the compositor does.
 */
class ShortcutKeys
{
public:
    ShortcutKeys() = default;
    ~ShortcutKeys();
    ShortcutKeys(const ShortcutKeys &) = delete;
    ShortcutKeys &operator=(const ShortcutKeys &) = delete;

    struct Key {
        uint32_t evdevCode = 0;
        bool shift = false; ///< the symbol is on the shift level
    };

    /// Key of @p keysym in the first layout; the keymap is (re)read when @p reload is set
    std::optional<Key> find(uint32_t keysym, bool reload = false);
    uint32_t controlMask();
    uint32_t shiftMask();

private:
    bool load();

    xkb_context *m_context = nullptr;
    xkb_keymap *m_keymap = nullptr;
};

} // namespace core
