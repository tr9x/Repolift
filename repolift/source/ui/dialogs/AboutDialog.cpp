/*
 * RepoLift — About dialog implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/dialogs/AboutDialog.hpp"

#include "core/AppInfo.hpp"
#include "ui/settings/AboutSupportWidget.hpp"

#include <QEvent>
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

namespace rl {

AboutDialog::AboutDialog(QWidget* parent)
    : QDialog(parent)
{
    setMinimumWidth(640);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 16);
    layout->setSpacing(12);
    layout->addWidget(new AboutSupportWidget(this), 1);

    auto* buttons = new QHBoxLayout();
    buttons->addStretch(1);
    m_close = new QPushButton(this);
    m_close->setDefault(true);
    buttons->addWidget(m_close);
    layout->addLayout(buttons);
    connect(m_close, &QPushButton::clicked, this, &QDialog::accept);

    retranslateUi();
}

void AboutDialog::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QDialog::changeEvent(event);
}

void AboutDialog::retranslateUi()
{
    setWindowTitle(tr("About %1").arg(QString(app::kDisplayName)));
    m_close->setText(tr("Close"));
}

} // namespace rl
