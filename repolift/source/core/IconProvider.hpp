/*
 * RepoLift — icons: freedesktop / Breeze theme first, embedded monochrome SVG as a fallback.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QIcon>
#include <QString>

namespace rl::icons {

/// Where the icon is drawn: on a normal surface (text colour) or on an accent-coloured button
/// (the colour of text on the accent, usually white).
enum class Tint { Normal, OnAccent };

/// `name` is a freedesktop icon name (e.g. "edit-copy").
///  - Tint::Normal:   the icon theme is used as it is; when it has no such icon, the embedded SVG
///                    ":/icons/fallback/<name>.svg" is drawn in the current text colour.
///  - Tint::OnAccent: the embedded SVG (or, when there is none, the theme icon) is recoloured to the
///                    "text on accent" colour so it matches the label of a primary button.
/// Recoloured icons follow the palette at paint time, so they stay correct when the colour scheme
/// of the desktop changes while the program is running.
[[nodiscard]] QIcon get(const QString& name, Tint tint = Tint::Normal);

} // namespace rl::icons
