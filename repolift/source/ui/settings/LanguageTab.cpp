/*
 * RepoLift — language tab implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/settings/LanguageTab.hpp"

#include "core/Theme.hpp"
#include "ui/UiHelpers.hpp"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QVBoxLayout>

namespace rl {

LanguageTab::LanguageTab(const AppContext& context, QWidget* parent)
    : QWidget(parent)
    , m_ctx(context)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    QFrame* languageCard = ui::makeCard(this);
    auto* languageLayout = new QVBoxLayout(languageCard);
    languageLayout->setContentsMargins(20, 16, 20, 16);
    languageLayout->setSpacing(10);
    m_languageTitle = ui::makeLabel({}, "heading", languageCard);
    m_languageHint = ui::makeWrappedLabel({}, "hint", languageCard);
    m_polish = new QRadioButton(QStringLiteral("Polski"), languageCard);
    m_english = new QRadioButton(QStringLiteral("English"), languageCard);
    languageLayout->addWidget(m_languageTitle);
    languageLayout->addWidget(m_languageHint);
    languageLayout->addWidget(m_polish);
    languageLayout->addWidget(m_english);
    root->addWidget(languageCard);

    QFrame* appearanceCard = ui::makeCard(this);
    auto* appearanceLayout = new QVBoxLayout(appearanceCard);
    appearanceLayout->setContentsMargins(20, 16, 20, 16);
    appearanceLayout->setSpacing(10);
    auto* titleRow = new QHBoxLayout();
    m_appearanceTitle = ui::makeLabel({}, "heading", appearanceCard);
    m_appearanceBadge = ui::makeBadge({}, "info", appearanceCard);
    titleRow->addWidget(m_appearanceTitle);
    titleRow->addWidget(m_appearanceBadge);
    titleRow->addStretch(1);
    appearanceLayout->addLayout(titleRow);
    m_appearanceText = ui::makeWrappedLabel({}, "hint", appearanceCard);
    appearanceLayout->addWidget(m_appearanceText);
    root->addWidget(appearanceCard);
    root->addStretch(1);

    connect(m_polish, &QRadioButton::clicked, this, [this] { m_ctx.language->apply(Language::Polish); });
    connect(m_english, &QRadioButton::clicked, this, [this] { m_ctx.language->apply(Language::English); });
    connect(m_ctx.language, &LanguageManager::languageChanged, this, [this] { syncSelection(); });

    syncSelection();
    retranslateUi();
}

void LanguageTab::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange || event->type() == QEvent::PaletteChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

void LanguageTab::syncSelection()
{
    const bool polish = m_ctx.language->current() == Language::Polish;
    m_polish->setChecked(polish);
    m_english->setChecked(!polish);
}

void LanguageTab::retranslateUi()
{
    m_languageTitle->setText(tr("Interface language"));
    m_languageHint->setText(tr("The whole interface switches immediately – no restart needed. You can also use the "
                               "PL / EN buttons in the toolbar."));
    m_polish->setToolTip(tr("Switch the interface to Polish"));
    m_english->setToolTip(tr("Switch the interface to English"));

    m_appearanceTitle->setText(tr("Appearance"));
    ui::setBadge(m_appearanceBadge, theme::isDark(palette()) ? tr("Dark") : tr("Light"), "info");
    m_appearanceText->setText(tr("Colours follow your KDE Plasma colour scheme and accent colour automatically "
                                 "(Breeze Light, Breeze Dark or any other scheme). Change them in System Settings → "
                                 "Colours & Themes; RepoLift updates at once."));
}

} // namespace rl
