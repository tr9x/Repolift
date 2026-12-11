/*
 * RepoLift — notice bar implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/widgets/NoticeBar.hpp"

#include "core/IconProvider.hpp"
#include "ui/UiHelpers.hpp"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace rl {

NoticeBar::NoticeBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("NoticeBar"));
    setProperty("severity", QStringLiteral("info"));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 10, 10, 10);
    layout->setSpacing(12);

    m_icon = new QLabel(this);
    m_icon->setFixedSize(24, 24);
    m_icon->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_icon, 0, Qt::AlignTop);

    auto* texts = new QVBoxLayout();
    texts->setSpacing(2);
    m_title = new QLabel(this);
    QFont titleFont = m_title->font();
    titleFont.setBold(true);
    m_title->setFont(titleFont);
    m_title->setWordWrap(true);
    m_message = new QLabel(this);
    m_message->setWordWrap(true);
    m_message->setTextInteractionFlags(Qt::TextSelectableByMouse);
    texts->addWidget(m_title);
    texts->addWidget(m_message);
    layout->addLayout(texts, 1);

    m_action = new QPushButton(this);
    m_action->setProperty("role", QStringLiteral("primary"));
    m_action->setCursor(Qt::PointingHandCursor);
    layout->addWidget(m_action, 0, Qt::AlignVCenter);

    m_close = new QToolButton(this);
    m_close->setCursor(Qt::PointingHandCursor);
    layout->addWidget(m_close, 0, Qt::AlignTop);

    m_autoHide.setSingleShot(true);
    connect(&m_autoHide, &QTimer::timeout, this, &NoticeBar::dismiss);
    connect(m_close, &QToolButton::clicked, this, &NoticeBar::dismiss);
    connect(m_action, &QPushButton::clicked, this, [this] {
        const std::function<void()> action = m_current.action;  // dismiss() clears the notice
        dismiss();
        if (action) {
            action();
        }
    });

    retranslateUi();
    hide();
}

void NoticeBar::showNotice(const Notice& notice)
{
    m_current = notice;
    const char* severity = "info";
    int autoHideMs = 14000;
    switch (notice.severity) {
    case Severity::Info:
        severity = "info";
        break;
    case Severity::Success:
        severity = "success";
        autoHideMs = 10000;
        break;
    case Severity::Warning:
        severity = "warning";
        autoHideMs = 0;
        break;
    case Severity::Error:
        severity = "error";
        autoHideMs = 0;
        break;
    }
    setProperty("severity", QString::fromLatin1(severity));
    ui::repolish(this);

    m_title->setText(notice.title);
    m_title->setVisible(!notice.title.isEmpty());
    m_message->setText(notice.message);
    m_message->setVisible(!notice.message.isEmpty());
    m_action->setText(notice.actionLabel);
    m_action->setVisible(!notice.actionLabel.isEmpty() && static_cast<bool>(notice.action));
    refreshIcon();

    m_autoHide.stop();
    if (autoHideMs > 0) {
        m_autoHide.start(autoHideMs);
    }
    show();
}

void NoticeBar::dismiss()
{
    m_autoHide.stop();
    m_current = Notice{};
    hide();
}

void NoticeBar::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
        retranslateNotice();
    } else if (event->type() == QEvent::PaletteChange) {
        refreshIcon();
    }
    QFrame::changeEvent(event);
}

void NoticeBar::refreshIcon()
{
    m_icon->setPixmap(ui::severityPixmap(m_current.severity, QSize(22, 22), palette()));
    m_close->setIcon(icons::get(QStringLiteral("window-close")));
}

void NoticeBar::retranslateUi()
{
    m_close->setToolTip(tr("Dismiss"));
}

void NoticeBar::retranslateNotice()
{
    if (m_current.title.isEmpty() && m_current.message.isEmpty()) {
        return;   // nothing is shown
    }
    if (!m_current.retranslate) {
        dismiss();   // the text is already in the old language and cannot be regenerated
        return;
    }
    Notice fresh = m_current;
    fresh.retranslate(fresh);
    showNotice(fresh);
}

} // namespace rl
