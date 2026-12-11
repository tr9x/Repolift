/*
 * RepoLift — identity tab implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/settings/IdentityTab.hpp"

#include "core/FixExecutor.hpp"
#include "core/GitHubApi.hpp"
#include "core/GitService.hpp"
#include "core/IconProvider.hpp"
#include "core/Notifier.hpp"
#include "ui/UiHelpers.hpp"

#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>

namespace rl {

namespace {
bool looksLikeEmail(const QString& text)
{
    static const QRegularExpression pattern(QStringLiteral("^[^@\\s]+@[^@\\s]+\\.[^@\\s]+$"));
    return pattern.match(text).hasMatch();
}
}

IdentityTab::IdentityTab(const AppContext& context, QWidget* parent)
    : QWidget(parent)
    , m_ctx(context)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    QFrame* card = ui::makeCard(this);
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(10);

    m_intro = ui::makeWrappedLabel({}, nullptr, card);
    layout->addWidget(m_intro);

    auto* form = new QFormLayout();
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(10);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    m_name = new QLineEdit(card);
    m_email = new QLineEdit(card);
    m_nameLabel = new QLabel(card);
    m_emailLabel = new QLabel(card);
    form->addRow(m_nameLabel, m_name);
    form->addRow(m_emailLabel, m_email);
    layout->addLayout(form);

    m_emailHint = ui::makeWrappedLabel({}, "hint", card);
    layout->addWidget(m_emailHint);

    auto* buttons = new QHBoxLayout();
    m_fromGitHub = new QPushButton(card);
    m_save = new QPushButton(card);
    ui::setRole(m_save, "primary");
    m_state = ui::makeLabel({}, "subtle", card);
    buttons->addWidget(m_fromGitHub);
    buttons->addWidget(m_state, 1);
    buttons->addWidget(m_save);
    layout->addLayout(buttons);
    root->addWidget(card);
    root->addStretch(1);

    connect(m_name, &QLineEdit::textEdited, this, [this] {
        m_dirty = true;
        validate();
    });
    connect(m_email, &QLineEdit::textEdited, this, [this] {
        m_dirty = true;
        validate();
    });
    connect(m_name, &QLineEdit::returnPressed, this, &IdentityTab::save);
    connect(m_email, &QLineEdit::returnPressed, this, &IdentityTab::save);
    connect(m_save, &QPushButton::clicked, this, &IdentityTab::save);
    connect(m_fromGitHub, &QPushButton::clicked, this, &IdentityTab::useGitHubData);
    connect(m_ctx.github, &GitHubApi::profileChanged, this, [this] {
        m_fromGitHub->setEnabled(m_ctx.github->profile().isValid());
    });

    retranslateUi();
    validate();
    reload();
}

void IdentityTab::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

void IdentityTab::retranslateUi()
{
    m_intro->setText(tr("Git writes this name and e-mail address into every commit you make. They are stored in your "
                        "global git configuration (~/.gitconfig) and are visible to everyone who can see the repository."));
    m_nameLabel->setText(tr("Name (user.name)"));
    m_emailLabel->setText(tr("E-mail (user.email)"));
    m_name->setPlaceholderText(tr("Your name"));
    m_email->setPlaceholderText(tr("you@example.com"));
    m_emailHint->setText(tr("Tip: to keep your real e-mail address out of public commits, use GitHub's private "
                            "\"noreply\" address – the button below fills it in for you."));
    m_fromGitHub->setText(tr("Use my GitHub data"));
    m_fromGitHub->setIcon(icons::get(QStringLiteral("user-identity")));
    m_fromGitHub->setToolTip(tr("Fill in your GitHub name and your private noreply e-mail address"));
    m_fromGitHub->setEnabled(m_ctx.github->profile().isValid());
    m_save->setText(tr("Save"));
    m_save->setIcon(icons::get(QStringLiteral("document-save"), icons::Tint::OnAccent));
    m_save->setToolTip(tr("Write the values to the global git configuration (Enter)"));
}

void IdentityTab::validate()
{
    const bool nameOk = !m_name->text().trimmed().isEmpty();
    const bool emailOk = looksLikeEmail(m_email->text().trimmed());
    ui::setInvalid(m_name, m_dirty && !nameOk);
    ui::setInvalid(m_email, m_dirty && !emailOk);
    m_save->setEnabled(!m_saving && nameOk && emailOk);
}

void IdentityTab::reload()
{
    if (m_dirty) {
        return;
    }
    m_ctx.git->readIdentity(this, [this](const QString& name, const QString& email) {
        if (m_dirty) {
            return;
        }
        m_name->setText(name);
        m_email->setText(email);
        m_state->setText(name.isEmpty() || email.isEmpty() ? tr("Not configured yet.") : tr("Loaded from git."));
        validate();
    });
}

void IdentityTab::useGitHubData()
{
    const UserProfile& profile = m_ctx.github->profile();
    if (!profile.isValid()) {
        return;
    }
    m_name->setText(profile.name.isEmpty() ? profile.login : profile.name);
    m_email->setText(profile.noreplyEmail());
    m_dirty = true;
    validate();
}

void IdentityTab::save()
{
    validate();
    if (!m_save->isEnabled()) {
        return;
    }
    m_saving = true;
    validate();
    m_ctx.git->writeIdentity(m_name->text().trimmed(), m_email->text().trimmed(), this,
                             [this](bool ok, const QString& error) {
                                 m_saving = false;
                                 validate();
                                 if (!ok) {
                                     m_ctx.fixes->report(tr("Saving the git identity"), error);
                                     return;
                                 }
                                 m_dirty = false;
                                 m_state->setText(tr("Saved."));
                                 m_ctx.notifier->notify(Severity::Success, tr("Git identity saved"),
                                                        tr("New commits will use this name and e-mail address."));
                             });
}

} // namespace rl
