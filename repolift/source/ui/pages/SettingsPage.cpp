/*
 * RepoLift — settings page implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/pages/SettingsPage.hpp"

#include "core/IconProvider.hpp"
#include "core/Settings.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/settings/AboutSupportWidget.hpp"
#include "ui/settings/IdentityTab.hpp"
#include "ui/settings/KeysTab.hpp"
#include "ui/settings/LanguageTab.hpp"
#include "ui/settings/TokenTab.hpp"

#include <QLabel>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

namespace rl {

namespace {
/// Wraps a tab in a scroll area so small windows stay usable.
QScrollArea* scrollable(QWidget* content, QWidget* parent)
{
    auto* area = new QScrollArea(parent);
    area->setObjectName(QStringLiteral("PageScroll"));
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* holder = new QWidget(area);
    holder->setObjectName(QStringLiteral("PageRoot"));
    auto* layout = new QVBoxLayout(holder);
    layout->setContentsMargins(4, 14, 14, 14);
    layout->addWidget(content);
    area->setWidget(holder);
    return area;
}
}

SettingsPage::SettingsPage(const AppContext& context, QWidget* parent)
    : PageBase(context, parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(26, 22, 22, 14);
    root->setSpacing(4);

    m_title = ui::makeLabel({}, "title", this);
    m_subtitle = ui::makeWrappedLabel({}, "subtle", this);
    root->addWidget(m_title);
    root->addWidget(m_subtitle);

    m_tabs = new QTabWidget(this);
    m_tabs->setDocumentMode(true);
    m_keys = new KeysTab(m_ctx, this);
    m_token = new TokenTab(m_ctx, this);
    m_identity = new IdentityTab(m_ctx, this);
    auto* language = new LanguageTab(m_ctx, this);
    auto* about = new AboutSupportWidget(this);

    m_tabs->addTab(scrollable(m_keys, m_tabs), QString());
    m_tabs->addTab(scrollable(m_token, m_tabs), QString());
    m_tabs->addTab(scrollable(m_identity, m_tabs), QString());
    m_tabs->addTab(scrollable(language, m_tabs), QString());
    m_tabs->addTab(scrollable(about, m_tabs), QString());
    root->addSpacing(6);
    root->addWidget(m_tabs, 1);

    connect(m_keys, &KeysTab::sshStatusChanged, this, &SettingsPage::sshStatusChanged);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int index) {
        m_ctx.settings->set(keys::kSettingsTab, index);
        if (index == static_cast<int>(SettingsTab::Token)) {
            m_token->refreshState();
        } else if (index == static_cast<int>(SettingsTab::Identity)) {
            m_identity->reload();
        }
    });

    const int saved = m_ctx.settings->get<int>(keys::kSettingsTab, 0);
    m_tabs->setCurrentIndex(saved >= 0 && saved < m_tabs->count() ? saved : 0);
    retranslateUi();
}

void SettingsPage::selectTab(SettingsTab tab)
{
    m_tabs->setCurrentIndex(static_cast<int>(tab));
}

void SettingsPage::onActivated()
{
    m_keys->reload();
    m_identity->reload();
    m_token->refreshState();
}

void SettingsPage::refresh()
{
    onActivated();
}

void SettingsPage::testSshConnection()
{
    m_keys->testConnection(false);
}

void SettingsPage::retranslateUi()
{
    m_title->setText(tr("Keys and Settings"));
    m_subtitle->setText(tr("SSH keys for git, the GitHub token for the web API, your git identity, the language and "
                           "information about the author."));
    m_tabs->setTabText(0, tr("SSH keys"));
    m_tabs->setTabIcon(0, icons::get(QStringLiteral("dialog-password")));
    m_tabs->setTabText(1, tr("GitHub token"));
    m_tabs->setTabIcon(1, icons::get(QStringLiteral("user-identity")));
    m_tabs->setTabText(2, tr("Git identity"));
    m_tabs->setTabIcon(2, icons::get(QStringLiteral("vcs-commit")));
    m_tabs->setTabText(3, tr("Language"));
    m_tabs->setTabIcon(3, icons::get(QStringLiteral("preferences-desktop-locale")));
    m_tabs->setTabText(4, tr("About / Support"));
    m_tabs->setTabIcon(4, icons::get(QStringLiteral("help-about")));
}

} // namespace rl
