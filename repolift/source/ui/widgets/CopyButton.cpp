/*
 * RepoLift — copy button implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/widgets/CopyButton.hpp"

#include "core/IconProvider.hpp"
#include "ui/UiHelpers.hpp"

#include <QClipboard>
#include <QDynamicPropertyChangeEvent>
#include <QEvent>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QScopedValueRollback>

#include <algorithm>

namespace rl {

CopyButton::CopyButton(QWidget* parent)
    : QPushButton(parent)
{
    setCursor(Qt::PointingHandCursor);
    m_resetTimer.setSingleShot(true);
    m_resetTimer.setInterval(1800);
    connect(&m_resetTimer, &QTimer::timeout, this, [this] {
        m_confirmed = false;
        refreshAppearance();
    });
    connect(this, &QPushButton::clicked, this, &CopyButton::copyNow);
    refreshAppearance();
}

void CopyButton::setCopyText(const QString& text)
{
    m_text = text;
    m_source = nullptr;
}

void CopyButton::setCopySource(std::function<QString()> source)
{
    m_source = std::move(source);
}

void CopyButton::setIdleText(const QString& text)
{
    m_idleText = text;
    refreshAppearance();
}

void CopyButton::copyNow()
{
    const QString text = m_source ? m_source() : m_text;
    if (text.isEmpty()) {
        return;
    }
    QGuiApplication::clipboard()->setText(text);
    m_confirmed = true;
    m_resetTimer.start();
    refreshAppearance();
    emit copied();
}

void CopyButton::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange || event->type() == QEvent::PaletteChange) {
        refreshAppearance();
    }
    QPushButton::changeEvent(event);
}

bool CopyButton::event(QEvent* event)
{
    if (event->type() == QEvent::DynamicPropertyChange) {
        const auto* change = static_cast<QDynamicPropertyChangeEvent*>(event);
        if (change->propertyName() == "role") {
            refreshAppearance();   // a primary button has an accent background: its icon needs another colour
        }
    }
    return QPushButton::event(event);
}

void CopyButton::refreshAppearance()
{
    // Re-polishing a widget makes the style sheet reset its palette, which raises a PaletteChange
    // event for this very button, which would call this function again - without this guard that
    // loop never ends (and crashes the program when the system colour scheme changes).
    if (m_refreshing) {
        return;
    }
    const QScopedValueRollback<bool> guard(m_refreshing, true);

    const QString idle = m_idleText.isEmpty() ? tr("Copy") : m_idleText;
    const QString confirmed = tr("Copied!");
    setText(m_confirmed ? confirmed : idle);
    const bool primary = property("role").toString() == QLatin1String("primary");
    setIcon(icons::get(m_confirmed ? QStringLiteral("dialog-ok-apply") : QStringLiteral("edit-copy"),
                       primary ? icons::Tint::OnAccent : icons::Tint::Normal));
    if (property("confirmed").toBool() != m_confirmed) {
        setProperty("confirmed", m_confirmed);   // the style sheet colours the "Copied!" state
        ui::repolish(this);
    }

    // Both labels must fit, otherwise the button would jump in size when the text changes.
    const QFontMetrics metrics(font());
    const int widest = std::max(metrics.horizontalAdvance(idle), metrics.horizontalAdvance(confirmed));
    setMinimumWidth(widest + iconSize().width() + 44);
}

} // namespace rl
