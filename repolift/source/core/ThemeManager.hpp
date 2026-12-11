/*
 * RepoLift — modern QSS theme generated from the live Breeze palette (light / dark / accent colour).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include <QFont>
#include <QObject>
#include <QPalette>
#include <QString>
#include <QTimer>

namespace rl {

/// Watches the application palette (KDE colour scheme / accent changes) and regenerates the
/// application style sheet, so the UI follows the system theme without a restart.
class ThemeManager : public QObject {
    Q_OBJECT
public:
    explicit ThemeManager(QObject* parent = nullptr);

    /// Builds the style sheet from the current palette and applies it (no-op when unchanged).
    void apply();

    [[nodiscard]] static QString buildStyleSheet(const QPalette& palette, const QFont& font);

signals:
    void themeChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QTimer m_debounce;
    QString m_applied;
};

} // namespace rl
