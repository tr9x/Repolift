/*
 * RepoLift — small helpers shared by the widgets (style-sheet properties, cards, formatting).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/Notifier.hpp"

#include <QFrame>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPixmap>
#include <QSize>
#include <QString>
#include <QStyle>
#include <QWidget>

namespace rl::ui {

/// Re-applies the style sheet after a dynamic property changed.
inline void repolish(QWidget* widget)
{
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

/// Sets the `role` property used by the style sheet (title, heading, subtle, hint, primary, ...).
inline void setRole(QWidget* widget, const char* role)
{
    widget->setProperty("role", QString::fromLatin1(role));
    repolish(widget);
}

/// A rounded "card" surface (see QFrame[card="true"] in the style sheet).
[[nodiscard]] inline QFrame* makeCard(QWidget* parent = nullptr)
{
    auto* card = new QFrame(parent);
    card->setFrameShape(QFrame::NoFrame);
    card->setProperty("card", true);
    return card;
}

[[nodiscard]] inline QLabel* makeLabel(const QString& text, const char* role = nullptr, QWidget* parent = nullptr)
{
    auto* label = new QLabel(text, parent);
    if (role != nullptr) {
        label->setProperty("role", QString::fromLatin1(role));
    }
    return label;
}

/// A label that wraps long text and keeps its natural height inside layouts.
[[nodiscard]] inline QLabel* makeWrappedLabel(const QString& text, const char* role = nullptr, QWidget* parent = nullptr)
{
    QLabel* label = makeLabel(text, role, parent);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

/// Pill-shaped status label: kind is one of neutral, info, success, warning, danger.
inline void setBadge(QLabel* label, const QString& text, const char* kind)
{
    label->setText(text);
    label->setProperty("badge", QString::fromLatin1(kind));
    repolish(label);
}

[[nodiscard]] inline QLabel* makeBadge(const QString& text, const char* kind, QWidget* parent = nullptr)
{
    auto* label = new QLabel(parent);
    label->setAlignment(Qt::AlignCenter);
    setBadge(label, text, kind);
    return label;
}

inline void setInvalid(QLineEdit* edit, bool invalid)
{
    if (edit->property("invalid").toBool() != invalid) {
        edit->setProperty("invalid", invalid);
        repolish(edit);
    }
}

/// "1.5 MB" in the current UI language (GitHub's "MB" means MiB, so the traditional format is used).
[[nodiscard]] inline QString humanSize(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

/// Icon for a notice / message of the given severity (tinted with the severity colour when the
/// icon comes from the embedded monochrome set).
[[nodiscard]] QPixmap severityPixmap(Severity severity, const QSize& size, const QPalette& palette);

/// Opens `url` in the default browser; returns false when no handler is available.
bool openInBrowser(const QString& url);

} // namespace rl::ui
