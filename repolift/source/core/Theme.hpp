/*
 * RepoLift — colour helpers derived from the active QPalette (Breeze light / dark, accent colour).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QColor>
#include <QPalette>
#include <QString>

namespace rl::theme {

[[nodiscard]] inline bool isDark(const QPalette& p)
{
    return p.color(QPalette::Active, QPalette::Window).lightness() < 128;
}

/// Linear blend: t = 0 gives `a`, t = 1 gives `b`.
[[nodiscard]] inline QColor mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() * (1.0 - t) + b.redF() * t, a.greenF() * (1.0 - t) + b.greenF() * t,
                            a.blueF() * (1.0 - t) + b.blueF() * t, a.alphaF() * (1.0 - t) + b.alphaF() * t);
}

[[nodiscard]] inline QColor withAlpha(QColor color, int alpha)
{
    color.setAlpha(alpha);
    return color;
}

[[nodiscard]] inline QColor window(const QPalette& p) { return p.color(QPalette::Active, QPalette::Window); }
[[nodiscard]] inline QColor text(const QPalette& p) { return p.color(QPalette::Active, QPalette::WindowText); }
[[nodiscard]] inline QColor base(const QPalette& p) { return p.color(QPalette::Active, QPalette::Base); }
[[nodiscard]] inline QColor accent(const QPalette& p) { return p.color(QPalette::Active, QPalette::Highlight); }
[[nodiscard]] inline QColor accentText(const QPalette& p)
{
    return p.color(QPalette::Active, QPalette::HighlightedText);
}

[[nodiscard]] inline QColor subtleText(const QPalette& p) { return mix(text(p), window(p), 0.40); }
[[nodiscard]] inline QColor border(const QPalette& p) { return mix(window(p), text(p), 0.16); }
[[nodiscard]] inline QColor borderStrong(const QPalette& p) { return mix(window(p), text(p), 0.30); }

/// Surface of cards: lighter than the window in both themes.
[[nodiscard]] inline QColor card(const QPalette& p)
{
    return isDark(p) ? mix(window(p), Qt::white, 0.045) : base(p);
}

[[nodiscard]] inline QColor input(const QPalette& p)
{
    return isDark(p) ? mix(card(p), Qt::black, 0.28) : base(p);
}

// Status colours (explicit indicators; tuned for contrast on light and dark surfaces).
[[nodiscard]] inline QColor success(const QPalette& p) { return isDark(p) ? QColor(0x4C, 0xC3, 0x8A) : QColor(0x1E, 0x8E, 0x5A); }
[[nodiscard]] inline QColor warning(const QPalette& p) { return isDark(p) ? QColor(0xF2, 0xB8, 0x4B) : QColor(0xB2, 0x6A, 0x00); }
[[nodiscard]] inline QColor danger(const QPalette& p) { return isDark(p) ? QColor(0xFF, 0x7B, 0x72) : QColor(0xD3, 0x2F, 0x2F); }

[[nodiscard]] inline QString hex(const QColor& color) { return color.name(QColor::HexRgb); }

[[nodiscard]] inline QString rgba(const QColor& color)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)").arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.alpha());
}

} // namespace rl::theme
