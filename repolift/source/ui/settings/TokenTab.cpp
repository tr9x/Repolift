/*
 * RepoLift — token tab implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/settings/TokenTab.hpp"

#include "core/AppInfo.hpp"
#include "core/FixExecutor.hpp"
#include "core/GitHubApi.hpp"
#include "core/IconProvider.hpp"
#include "core/Notifier.hpp"
#include "core/TokenStore.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/widgets/AvatarLabel.hpp"

#include <QAction>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace rl {

TokenTab::TokenTab(const AppContext& context, QWidget* parent)
    : QWidget(parent)
    , m_ctx(context)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    // --- card 1: token entry -----------------------------------------------------------------------
    QFrame* entry = ui::makeCard(this);
    auto* entryLayout = new QVBoxLayout(entry);
    entryLayout->setContentsMargins(20, 16, 20, 16);
    entryLayout->setSpacing(10);

    m_intro = ui::makeWrappedLabel({}, nullptr, entry);
    entryLayout->addWidget(m_intro);
    m_howTo = ui::makeWrappedLabel({}, "hint", entry);
    entryLayout->addWidget(m_howTo);

    auto* links = new QHBoxLayout();
    m_openClassic = new QPushButton(entry);
    m_openFineGrained = new QPushButton(entry);
    links->addWidget(m_openClassic);
    links->addWidget(m_openFineGrained);
    links->addStretch(1);
    entryLayout->addLayout(links);

    m_tokenLabel = ui::makeLabel({}, "subtle", entry);
    entryLayout->addWidget(m_tokenLabel);
    m_token = new QLineEdit(entry);
    m_token->setEchoMode(QLineEdit::Password);
    m_token->setClearButtonEnabled(true);
    m_token->setMaxLength(400);
    m_toggleVisible = m_token->addAction(icons::get(QStringLiteral("view-visible")), QLineEdit::TrailingPosition);
    m_toggleVisible->setCheckable(true);
    entryLayout->addWidget(m_token);

    auto* buttons = new QHBoxLayout();
    m_verify = new QPushButton(entry);
    ui::setRole(m_verify, "primary");
    m_remove = new QPushButton(entry);
    ui::setRole(m_remove, "danger");
    buttons->addWidget(m_verify);
    buttons->addWidget(m_remove);
    buttons->addStretch(1);
    entryLayout->addLayout(buttons);
    root->addWidget(entry);

    // --- card 2: profile ------------------------------------------------------------------------------
    QFrame* profile = ui::makeCard(this);
    auto* profileLayout = new QVBoxLayout(profile);
    profileLayout->setContentsMargins(20, 16, 20, 16);
    profileLayout->setSpacing(10);
    m_profileTitle = ui::makeLabel({}, "heading", profile);
    profileLayout->addWidget(m_profileTitle);

    auto* row = new QHBoxLayout();
    row->setSpacing(16);
    m_avatar = new AvatarLabel(72, profile);
    row->addWidget(m_avatar, 0, Qt::AlignTop);
    auto* texts = new QVBoxLayout();
    texts->setSpacing(4);
    m_login = ui::makeLabel({}, "title", profile);
    m_name = ui::makeLabel({}, "subtle", profile);
    texts->addWidget(m_login);
    texts->addWidget(m_name);
    auto* badges = new QHBoxLayout();
    badges->setSpacing(8);
    m_storageBadge = ui::makeBadge({}, "neutral", profile);
    m_scopeBadge = ui::makeBadge({}, "neutral", profile);
    badges->addWidget(m_storageBadge);
    badges->addWidget(m_scopeBadge);
    badges->addStretch(1);
    texts->addLayout(badges);
    m_scopeHint = ui::makeWrappedLabel({}, "hint", profile);
    texts->addWidget(m_scopeHint);
    m_openProfile = new QPushButton(profile);
    m_openProfile->setProperty("role", QStringLiteral("flat"));
    auto* profileButtons = new QHBoxLayout();
    profileButtons->addWidget(m_openProfile);
    profileButtons->addStretch(1);
    texts->addLayout(profileButtons);
    row->addLayout(texts, 1);
    profileLayout->addLayout(row);
    root->addWidget(profile);
    root->addStretch(1);

    connect(m_toggleVisible, &QAction::toggled, this, [this](bool visible) {
        m_token->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
        m_toggleVisible->setIcon(icons::get(visible ? QStringLiteral("view-hidden") : QStringLiteral("view-visible")));
    });
    connect(m_openClassic, &QPushButton::clicked, this, [] { ui::openInBrowser(QString(app::kClassicTokenUrl)); });
    connect(m_openFineGrained, &QPushButton::clicked, this, [] { ui::openInBrowser(QString(app::kFineGrainedTokenUrl)); });
    connect(m_verify, &QPushButton::clicked, this, &TokenTab::verifyAndSave);
    connect(m_token, &QLineEdit::returnPressed, this, &TokenTab::verifyAndSave);
    connect(m_remove, &QPushButton::clicked, this, &TokenTab::removeToken);
    connect(m_openProfile, &QPushButton::clicked, this, [this] {
        const QString url = m_ctx.github->profile().htmlUrl;
        if (!url.isEmpty()) {
            ui::openInBrowser(url);
        }
    });
    connect(m_ctx.github, &GitHubApi::profileChanged, this, &TokenTab::updateProfile);
    connect(m_ctx.tokens, &TokenStore::tokenChanged, this, &TokenTab::updateProfile);
    connect(m_ctx.tokens, &TokenStore::operationFinished, this,
            [this](TokenStore::Operation operation, bool ok, const QString& error) {
                if (ok || operation == TokenStore::Operation::Load) {
                    return;
                }
                m_ctx.notifier->notify(Severity::Warning,
                                       operation == TokenStore::Operation::Save ? tr("The token could not be saved in KDE Wallet")
                                                                                : tr("The token could not be removed from KDE Wallet"),
                                       operation == TokenStore::Operation::Save
                                           ? tr("It will be kept only until you close RepoLift. Details: %1").arg(error)
                                           : error);
            });

    retranslateUi();
}

void TokenTab::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

void TokenTab::refreshState()
{
    updateProfile();
}

void TokenTab::retranslateUi()
{
    m_intro->setText(tr("GitHub's web API (creating repositories, listing them, publishing releases) needs a personal "
                        "access token. Git itself keeps using your SSH key. The token is stored only in KDE Wallet – "
                        "never in a plain file."));
    m_howTo->setText(tr("How to get one: open one of the buttons below, create a token and paste it here. A classic token "
                        "needs the \"repo\" permission (and \"admin:public_key\" if RepoLift should add SSH keys for you). "
                        "A fine-grained token needs read & write access to Administration and Contents, plus read "
                        "access to Metadata."));
    m_openClassic->setText(tr("Create a classic token"));
    m_openClassic->setIcon(icons::get(QStringLiteral("internet-web-browser")));
    m_openFineGrained->setText(tr("Create a fine-grained token"));
    m_openFineGrained->setIcon(icons::get(QStringLiteral("internet-web-browser")));
    m_tokenLabel->setText(tr("Personal access token"));
    m_token->setPlaceholderText(tr("ghp_… or github_pat_…"));
    m_toggleVisible->setToolTip(tr("Show or hide the token"));
    m_verify->setText(tr("Verify token and fetch profile"));
    m_verify->setIcon(icons::get(QStringLiteral("dialog-ok-apply"), icons::Tint::OnAccent));
    m_verify->setToolTip(tr("Checks the token with GitHub, stores it in KDE Wallet and shows your profile (Enter)"));
    m_remove->setText(tr("Remove token"));
    m_remove->setIcon(icons::get(QStringLiteral("edit-delete")));
    m_remove->setToolTip(tr("Deletes the stored token from KDE Wallet"));
    m_profileTitle->setText(tr("GitHub account"));
    m_openProfile->setText(tr("Open profile in the browser"));
    m_openProfile->setIcon(icons::get(QStringLiteral("internet-web-browser")));
    updateProfile();
}

void TokenTab::setBusy(bool busy)
{
    m_busy = busy;
    m_verify->setEnabled(!busy);
    m_token->setEnabled(!busy);
    m_verify->setText(busy ? tr("Verifying…") : tr("Verify token and fetch profile"));
    m_remove->setEnabled(!busy && m_ctx.tokens->hasToken());
}

void TokenTab::updateProfile()
{
    const UserProfile& profile = m_ctx.github->profile();
    const bool hasToken = m_ctx.tokens->hasToken();
    m_remove->setEnabled(!m_busy && hasToken);
    m_openProfile->setVisible(profile.isValid());

    if (!hasToken) {
        m_login->setText(tr("Not signed in"));
        m_name->setText(tr("No token is stored yet."));
        ui::setBadge(m_storageBadge, tr("No token"), "neutral");
        m_scopeBadge->hide();
        m_scopeHint->hide();
        m_avatar->clear();
        m_avatarUrl.clear();
        return;
    }

    ui::setBadge(m_storageBadge, m_ctx.tokens->isPersistent() ? tr("Stored in KDE Wallet") : tr("This session only"),
                 m_ctx.tokens->isPersistent() ? "success" : "warning");

    if (!profile.isValid()) {
        m_login->setText(tr("Token stored"));
        m_name->setText(tr("Not verified yet – press the verify button."));
        m_scopeBadge->hide();
        m_scopeHint->hide();
        m_avatar->clear();
        m_avatarUrl.clear();
        return;
    }

    m_login->setText(profile.login);
    m_name->setText(profile.name.isEmpty() ? tr("(no public name)") : profile.name);
    m_avatar->setPlaceholder(profile.login);
    if (profile.avatarUrl != m_avatarUrl) {
        m_avatarUrl = profile.avatarUrl;
        m_ctx.github->fetchAvatar(profile.avatarUrl, this, [this](const QPixmap& pixmap) { m_avatar->setAvatar(pixmap); });
    }

    m_scopeBadge->show();
    m_scopeHint->show();
    if (profile.scopes.isEmpty()) {
        ui::setBadge(m_scopeBadge, tr("Fine-grained token"), "info");
        m_scopeHint->setText(tr("GitHub does not list the permissions of fine-grained tokens. If creating a repository "
                                "fails, check that the token has Administration and Contents write access."));
    } else if (profile.scopes.contains(QStringLiteral("repo"))) {
        ui::setBadge(m_scopeBadge, tr("Permission \"repo\" OK"), "success");
        m_scopeHint->setText(tr("Permissions: %1").arg(profile.scopes.join(QStringLiteral(", "))));
    } else {
        ui::setBadge(m_scopeBadge, tr("Permission \"repo\" missing"), "warning");
        m_scopeHint->setText(tr("Without the \"repo\" permission RepoLift cannot create repositories. Permissions found: %1")
                                 .arg(profile.scopes.join(QStringLiteral(", "))));
    }
}

void TokenTab::verifyAndSave()
{
    if (m_busy) {
        return;
    }
    const QString typed = m_token->text().trimmed();
    if (typed.isEmpty() && !m_ctx.tokens->hasToken()) {
        m_ctx.notifier->notify(Severity::Warning, tr("Paste your token first"),
                               tr("Create a token with one of the buttons above and paste it into the field."));
        m_token->setFocus();
        return;
    }

    const QString previous = m_ctx.tokens->token();
    m_ctx.github->setToken(typed.isEmpty() ? previous : typed);
    setBusy(true);
    m_ctx.github->verifyToken(this, [this, typed, previous](const ApiResult<UserProfile>& result) {
        setBusy(false);
        if (!result.ok) {
            m_ctx.github->setToken(previous);   // keep working with the token that was valid before
            m_ctx.fixes->report(tr("Verifying the GitHub token"), result.error.summary());
            return;
        }
        if (!typed.isEmpty()) {
            m_ctx.tokens->save(typed);
            m_token->clear();
        }
        m_ctx.notifier->notify(Severity::Success, tr("Signed in as %1").arg(result.value.login),
                               tr("The token works and is stored for the next start."));
        updateProfile();
    });
}

void TokenTab::removeToken()
{
    const auto answer = QMessageBox::question(this, tr("Remove the token?"),
                                              tr("The token will be deleted from KDE Wallet. You will have to paste a "
                                                 "token again to create repositories or publish releases."),
                                              QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer != QMessageBox::Yes) {
        return;
    }
    m_ctx.tokens->remove();
    m_ctx.github->setToken(QString());
    m_ctx.github->clearProfile();
    updateProfile();
}

} // namespace rl
