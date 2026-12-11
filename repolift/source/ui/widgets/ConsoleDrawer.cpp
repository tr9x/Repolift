/*
 * RepoLift — console drawer implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/widgets/ConsoleDrawer.hpp"

#include "core/IconProvider.hpp"
#include "core/Settings.hpp"
#include "core/Theme.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/widgets/CopyButton.hpp"
#include "ui/widgets/ProgressStrip.hpp"

#include <QEvent>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QToolButton>
#include <QVBoxLayout>

namespace rl {

namespace {
constexpr int kBodyHeight = 230;
constexpr int kMaxLines = 4000;
}

ConsoleDrawer::ConsoleDrawer(ActivityLog* log, Settings* settings, QWidget* parent)
    : QFrame(parent)
    , m_log(log)
    , m_settings(settings)
{
    setObjectName(QStringLiteral("ConsoleDrawer"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 6, 12, 8);
    root->setSpacing(6);

    // --- header: always visible, so progress is never hidden --------------------------------------
    auto* header = new QHBoxLayout();
    header->setSpacing(10);

    m_toggle = new QToolButton(this);
    m_toggle->setCheckable(true);
    m_toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_toggle->setCursor(Qt::PointingHandCursor);
    header->addWidget(m_toggle);

    m_alert = ui::makeBadge({}, "danger", this);
    m_alert->hide();
    header->addWidget(m_alert);

    m_status = ui::makeLabel({}, "subtle", this);
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);  // long titles are clipped, not widened
    header->addWidget(m_status, 1);

    m_strip = new ProgressStrip(this);
    m_strip->setFixedWidth(220);
    header->addWidget(m_strip);

    m_copy = new CopyButton(this);
    m_copy->hide();
    header->addWidget(m_copy);

    m_clear = new QPushButton(this);
    m_clear->setProperty("role", QStringLiteral("flat"));
    m_clear->hide();
    header->addWidget(m_clear);
    root->addLayout(header);

    // --- body: the log itself -----------------------------------------------------------------------
    m_body = new QWidget(this);
    auto* bodyLayout = new QVBoxLayout(m_body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    m_view = new QPlainTextEdit(m_body);
    m_view->setObjectName(QStringLiteral("ConsoleView"));
    m_view->setReadOnly(true);
    m_view->setUndoRedoEnabled(false);
    m_view->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_view->setMaximumBlockCount(kMaxLines);
    m_view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    bodyLayout->addWidget(m_view);
    m_body->setMaximumHeight(0);
    root->addWidget(m_body);

    m_animation = new QPropertyAnimation(m_body, "maximumHeight", this);
    m_animation->setDuration(180);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);

    m_copy->setCopySource([this] { return m_view->toPlainText(); });
    connect(m_clear, &QPushButton::clicked, this, [this] {
        m_view->clear();
        m_lastWasProgress = false;
    });
    connect(m_toggle, &QToolButton::clicked, this, [this](bool checked) { setExpanded(checked); });

    connect(m_log, &ActivityLog::entry, this, &ConsoleDrawer::append);
    connect(m_log, &ActivityLog::busyChanged, this, [this](bool busy, const QString& title) {
        m_busy = busy;
        m_busyText = title;
        if (busy) {
            m_strip->setIndeterminate();
        } else {
            m_strip->setIdle();
            m_progressLabel.clear();
        }
        updateHeader();
    });
    connect(m_log, &ActivityLog::progressChanged, this, [this](int percent, const QString& label) {
        if (!m_busy) {
            return;
        }
        m_progressLabel = percent >= 0 && !label.isEmpty() ? QStringLiteral("%1 — %2%").arg(label).arg(percent)
                                                            : QString();
        if (percent >= 0) {
            m_strip->setPercent(percent);
        } else {
            m_strip->setIndeterminate();
        }
        updateHeader();
    });
    connect(m_log, &ActivityLog::taskFinished, this, [this](const QString& title, bool ok) {
        if (!m_log->isBusy()) {
            m_idleText = (ok ? QStringLiteral("✓ ") : QStringLiteral("✗ ")) + title;
            updateHeader();
        }
    });

    retranslateUi();
    setExpanded(m_settings->get<bool>(keys::kConsoleExpanded, false), false);
}

void ConsoleDrawer::setExpanded(bool expanded, bool animate)
{
    const bool changed = expanded != m_expanded;
    m_expanded = expanded;
    m_toggle->setChecked(expanded);
    m_copy->setVisible(expanded);
    m_clear->setVisible(expanded);
    if (expanded) {
        m_unseenProblems = 0;
    }

    m_animation->stop();
    const int target = expanded ? kBodyHeight : 0;
    if (animate && isVisible()) {
        m_animation->setStartValue(m_body->maximumHeight());
        m_animation->setEndValue(target);
        m_animation->start();
    } else {
        m_body->setMaximumHeight(target);
    }
    if (expanded) {
        QScrollBar* bar = m_view->verticalScrollBar();
        bar->setValue(bar->maximum());
    }
    updateHeader();
    if (changed) {
        m_settings->set(keys::kConsoleExpanded, expanded);
        emit expandedChanged(expanded);
    }
}

void ConsoleDrawer::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    } else if (event->type() == QEvent::PaletteChange) {
        m_toggle->setIcon(icons::get(m_expanded ? QStringLiteral("go-down") : QStringLiteral("go-up")));
    }
    QFrame::changeEvent(event);
}

void ConsoleDrawer::retranslateUi()
{
    m_toggle->setText(tr("Console"));
    m_toggle->setToolTip(tr("Show or hide the live console with the output of git and ssh (Ctrl+L)"));
    m_clear->setText(tr("Clear"));
    m_clear->setIcon(icons::get(QStringLiteral("edit-clear")));
    m_clear->setToolTip(tr("Remove all lines from the console"));
    m_copy->setIdleText(tr("Copy all"));
    m_copy->setToolTip(tr("Copy the whole console text to the clipboard"));
    m_view->setPlaceholderText(tr("The commands RepoLift runs and their output appear here in real time."));
    updateHeader();
}

void ConsoleDrawer::setIdleStatus(const QString& text, const char* role)
{
    m_status->setText(text);
    ui::setRole(m_status, role);
}

void ConsoleDrawer::updateHeader()
{
    m_toggle->setIcon(icons::get(m_expanded ? QStringLiteral("go-down") : QStringLiteral("go-up")));
    if (m_unseenProblems > 0 && !m_expanded) {
        ui::setBadge(m_alert, tr("%1 to review").arg(m_unseenProblems), "danger");
        m_alert->show();
    } else {
        m_alert->hide();
    }

    if (m_busy) {
        const QString text = m_progressLabel.isEmpty() ? m_busyText : m_busyText + QStringLiteral("  ·  ") + m_progressLabel;
        setIdleStatus(text, "heading");
    } else if (!m_idleText.isEmpty()) {
        setIdleStatus(m_idleText, "subtle");
    } else {
        setIdleStatus(tr("Ready"), "subtle");
    }
}

QColor ConsoleDrawer::colorFor(LogKind kind) const
{
    const QPalette& pal = palette();
    switch (kind) {
    case LogKind::Command: return theme::accent(pal);
    case LogKind::Stdout: return theme::text(pal);
    case LogKind::Stderr: return theme::warning(pal);
    case LogKind::Info: return theme::subtleText(pal);
    case LogKind::Success: return theme::success(pal);
    case LogKind::Warning: return theme::warning(pal);
    case LogKind::Error: return theme::danger(pal);
    case LogKind::Progress: return theme::subtleText(pal);
    }
    return theme::text(pal);
}

void ConsoleDrawer::append(LogKind kind, const QString& text)
{
    QScrollBar* bar = m_view->verticalScrollBar();
    const bool follow = bar->value() >= bar->maximum() - 4;

    QTextCharFormat format;
    format.setForeground(colorFor(kind));
    if (kind == LogKind::Command) {
        format.setFontWeight(QFont::Bold);
    }

    QTextCursor cursor(m_view->document());
    cursor.movePosition(QTextCursor::End);
    if (kind == LogKind::Progress && m_lastWasProgress) {
        // Progress lines are rewritten in place instead of flooding the console.
        cursor.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
        cursor.insertText(text, format);
    } else {
        if (!m_view->document()->isEmpty()) {
            cursor.insertBlock();
        }
        cursor.insertText(text, format);
    }
    m_lastWasProgress = (kind == LogKind::Progress);

    if (!m_expanded && (kind == LogKind::Error || kind == LogKind::Warning)) {
        ++m_unseenProblems;
        updateHeader();
    }
    if (follow) {
        bar->setValue(bar->maximum());
    }
}

} // namespace rl
