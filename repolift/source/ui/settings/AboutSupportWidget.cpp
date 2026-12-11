/*
 * RepoLift — About / Support implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/settings/AboutSupportWidget.hpp"

#include "core/AppInfo.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/widgets/CopyButton.hpp"

#include <QApplication>
#include <QDate>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace rl {

AboutSupportWidget::AboutSupportWidget(QWidget* parent)
    : QWidget(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    // --- identity card ----------------------------------------------------------------------------
    QFrame* identity = ui::makeCard(this);
    auto* identityLayout = new QHBoxLayout(identity);
    identityLayout->setContentsMargins(22, 20, 22, 20);
    identityLayout->setSpacing(18);

    m_icon = new QLabel(identity);
    m_icon->setPixmap(QIcon(QStringLiteral(":/icons/repolift.svg")).pixmap(QSize(72, 72)));
    identityLayout->addWidget(m_icon, 0, Qt::AlignTop);

    auto* identityText = new QVBoxLayout();
    identityText->setSpacing(6);
    auto* nameRow = new QHBoxLayout();
    nameRow->setSpacing(10);
    m_name = ui::makeLabel(QString(app::kDisplayName), "title", identity);
    m_version = ui::makeBadge({}, "info", identity);
    nameRow->addWidget(m_name);
    nameRow->addWidget(m_version);
    nameRow->addStretch(1);
    identityText->addLayout(nameRow);
    m_description = ui::makeWrappedLabel({}, nullptr, identity);
    identityText->addWidget(m_description);
    m_author = new QLabel(identity);
    m_author->setTextFormat(Qt::RichText);
    m_author->setTextInteractionFlags(Qt::TextSelectableByMouse);
    identityText->addWidget(m_author);
    m_copyright = ui::makeLabel({}, "hint", identity);
    identityText->addWidget(m_copyright);
    m_stack = ui::makeLabel({}, "hint", identity);
    identityText->addWidget(m_stack);
    identityLayout->addLayout(identityText, 1);
    root->addWidget(identity);

    // --- support card -------------------------------------------------------------------------------
    QFrame* support = ui::makeCard(this);
    auto* supportLayout = new QVBoxLayout(support);
    supportLayout->setContentsMargins(22, 18, 22, 18);
    supportLayout->setSpacing(10);
    m_supportTitle = ui::makeLabel({}, "heading", support);
    supportLayout->addWidget(m_supportTitle);
    m_supportNote = ui::makeWrappedLabel({}, nullptr, support);
    supportLayout->addWidget(m_supportNote);

    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(10);
    grid->setColumnStretch(1, 1);

    const auto addRow = [&](int row, QLabel*& label, QLabel*& value, CopyButton*& button, const QString& text) {
        label = ui::makeLabel({}, "subtle", support);
        value = new QLabel(text, support);
        value->setProperty("role", QStringLiteral("mono"));
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        QFont valueFont = value->font();
        valueFont.setPointSizeF(valueFont.pointSizeF() * 1.12);
        valueFont.setBold(true);
        value->setFont(valueFont);
        button = new CopyButton(support);
        button->setCopyText(text);
        grid->addWidget(label, row, 0);
        grid->addWidget(value, row, 1);
        grid->addWidget(button, row, 2);
    };
    addRow(0, m_recipientLabel, m_recipientValue, m_copyRecipient, QString(app::kAuthorName));
    addRow(1, m_ibanLabel, m_ibanValue, m_copyIban, QString(app::kIban));
    addRow(2, m_bicLabel, m_bicValue, m_copyBic, QString(app::kBic));
    supportLayout->addLayout(grid);

    m_thanks = ui::makeLabel({}, "subtle", support);
    supportLayout->addWidget(m_thanks);
    root->addWidget(support);

    auto* footer = new QHBoxLayout();
    m_aboutQt = new QPushButton(this);
    m_aboutQt->setProperty("role", QStringLiteral("flat"));
    footer->addWidget(m_aboutQt);
    footer->addStretch(1);
    root->addLayout(footer);
    root->addStretch(1);

    connect(m_aboutQt, &QPushButton::clicked, qApp, &QApplication::aboutQt);
    retranslateUi();
}

void AboutSupportWidget::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

void AboutSupportWidget::retranslateUi()
{
    ui::setBadge(m_version, QStringLiteral("v%1").arg(app::version()), "info");
    m_description->setText(tr("RepoLift uploads local project folders to GitHub: it creates repositories, "
                              "commits and pushes your changes over SSH keys, clones your repositories and "
                              "publishes releases with binaries – all from one clean window."));
    m_author->setText(tr("Author: %1").arg(QStringLiteral("%1 (%2)").arg(QString(app::kAuthorName), QString(app::kAuthorHandleHtml))));
    m_copyright->setText(tr("© %1 %2. Released under the MIT license.").arg(QDate::currentDate().year()).arg(QString(app::kAuthorName)));
    m_stack->setText(tr("Built with Qt %1 and C++20 for KDE Plasma.").arg(QString::fromLatin1(qVersion())));

    m_supportTitle->setText(tr("Support the project"));
    m_supportNote->setText(tr("If you find this software useful and would like to support its further development, "
                              "you are warmly invited to make a voluntary bank transfer. It is entirely optional – "
                              "the program stays free for everyone."));
    m_recipientLabel->setText(tr("Recipient"));
    m_ibanLabel->setText(tr("IBAN"));
    m_bicLabel->setText(tr("BIC / SWIFT"));
    m_thanks->setText(tr("Thank you for your support and for using RepoLift!"));
    m_aboutQt->setText(tr("About Qt"));
    m_aboutQt->setToolTip(tr("Show information about the Qt toolkit"));
    m_copyRecipient->setToolTip(tr("Copy the recipient name"));
    m_copyIban->setToolTip(tr("Copy the IBAN account number"));
    m_copyBic->setToolTip(tr("Copy the BIC / SWIFT code"));
}

} // namespace rl
