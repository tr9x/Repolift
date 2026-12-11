/*
 * RepoLift — collapsible live console at the bottom of the window (stdout / stderr, progress bar).
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/ActivityLog.hpp"

#include <QColor>
#include <QFrame>

class QLabel;
class QPlainTextEdit;
class QPropertyAnimation;
class QPushButton;
class QToolButton;

namespace rl {

class CopyButton;
class ProgressStrip;
class Settings;

class ConsoleDrawer : public QFrame {
    Q_OBJECT
public:
    ConsoleDrawer(ActivityLog* log, Settings* settings, QWidget* parent = nullptr);

    void setExpanded(bool expanded, bool animate = true);
    [[nodiscard]] bool isExpanded() const { return m_expanded; }

signals:
    void expandedChanged(bool expanded);

protected:
    void changeEvent(QEvent* event) override;

private:
    void append(LogKind kind, const QString& text);
    void setIdleStatus(const QString& text, const char* role);
    void updateHeader();
    void retranslateUi();
    [[nodiscard]] QColor colorFor(LogKind kind) const;

    ActivityLog* m_log;
    Settings* m_settings;
    QToolButton* m_toggle = nullptr;
    QLabel* m_alert = nullptr;
    QLabel* m_status = nullptr;
    ProgressStrip* m_strip = nullptr;
    CopyButton* m_copy = nullptr;
    QPushButton* m_clear = nullptr;
    QWidget* m_body = nullptr;
    QPlainTextEdit* m_view = nullptr;
    QPropertyAnimation* m_animation = nullptr;
    bool m_expanded = false;
    bool m_busy = false;
    bool m_lastWasProgress = false;
    int m_unseenProblems = 0;
    QString m_idleText;
    QString m_busyText;
    QString m_progressLabel;
};

} // namespace rl
