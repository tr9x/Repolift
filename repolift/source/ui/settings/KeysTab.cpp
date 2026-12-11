/*
 * RepoLift — SSH keys tab implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/settings/KeysTab.hpp"

#include "core/ActivityLog.hpp"
#include "core/AppInfo.hpp"
#include "core/FixExecutor.hpp"
#include "core/GitHubApi.hpp"
#include "core/IconProvider.hpp"
#include "core/Notifier.hpp"
#include "core/Settings.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/widgets/CopyButton.hpp"
#include "ui/widgets/ElidedLabel.hpp"
#include "ui/widgets/FlowLayout.hpp"

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSysInfo>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace rl {

namespace {
constexpr int kColActive = 0;
constexpr int kColName = 1;
constexpr int kColType = 2;
constexpr int kColFingerprint = 3;

QString defaultComment()
{
    QString user = qEnvironmentVariable("USER");
    if (user.isEmpty()) {
        user = qEnvironmentVariable("USERNAME", QStringLiteral("user"));
    }
    return user + QLatin1Char('@') + QSysInfo::machineHostName();
}
}

KeysTab::KeysTab(const AppContext& context, QWidget* parent)
    : QWidget(parent)
    , m_ctx(context)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    // --- card 1: the keys found on this computer --------------------------------------------------
    QFrame* listCard = ui::makeCard(this);
    auto* listLayout = new QVBoxLayout(listCard);
    listLayout->setContentsMargins(20, 16, 20, 16);
    listLayout->setSpacing(10);

    auto* listHeader = new QHBoxLayout();
    m_listTitle = ui::makeLabel({}, "heading", listCard);
    listHeader->addWidget(m_listTitle);
    listHeader->addStretch(1);
    m_automatic = new QPushButton(listCard);
    m_automatic->setProperty("role", QStringLiteral("flat"));
    m_refresh = new QPushButton(listCard);
    m_refresh->setProperty("role", QStringLiteral("flat"));
    listHeader->addWidget(m_automatic);
    listHeader->addWidget(m_refresh);
    listLayout->addLayout(listHeader);

    m_listHint = ui::makeWrappedLabel({}, "hint", listCard);
    listLayout->addWidget(m_listHint);

    m_tree = new QTreeWidget(listCard);
    m_tree->setColumnCount(4);
    m_tree->setRootIsDecorated(false);
    m_tree->setUniformRowHeights(true);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setMinimumHeight(130);
    m_tree->header()->setStretchLastSection(true);
    m_tree->header()->setSectionResizeMode(kColActive, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(kColName, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(kColType, QHeaderView::ResizeToContents);
    listLayout->addWidget(m_tree);

    m_details = ui::makeWrappedLabel({}, nullptr, listCard);
    m_details->setTextFormat(Qt::RichText);
    listLayout->addWidget(m_details);

    m_publicKey = new QPlainTextEdit(listCard);
    m_publicKey->setReadOnly(true);
    m_publicKey->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_publicKey->setFixedHeight(74);
    m_publicKey->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    listLayout->addWidget(m_publicKey);

    auto* actions = new FlowLayout(8, 8);   // wraps into a second row when the window is narrow
    m_copyKey = new CopyButton(listCard);
    ui::setRole(m_copyKey, "primary");
    m_useKey = new QPushButton(listCard);
    m_addToGitHub = new QPushButton(listCard);
    m_addToAgent = new QPushButton(listCard);
    m_openGitHubKeys = new QPushButton(listCard);
    m_openGitHubKeys->setProperty("role", QStringLiteral("flat"));
    actions->addWidget(m_copyKey);
    actions->addWidget(m_useKey);
    actions->addWidget(m_addToGitHub);
    actions->addWidget(m_addToAgent);
    actions->addWidget(m_openGitHubKeys);
    listLayout->addLayout(actions);
    root->addWidget(listCard);

    // --- card 2: connection test ---------------------------------------------------------------------
    QFrame* connCard = ui::makeCard(this);
    auto* connLayout = new QVBoxLayout(connCard);
    connLayout->setContentsMargins(20, 16, 20, 16);
    connLayout->setSpacing(8);
    auto* connRow = new QHBoxLayout();
    m_connTitle = ui::makeLabel({}, "heading", connCard);
    m_connBadge = ui::makeBadge({}, "neutral", connCard);
    m_testButton = new QPushButton(connCard);
    connRow->addWidget(m_connTitle);
    connRow->addWidget(m_connBadge);
    connRow->addStretch(1);
    connRow->addWidget(m_testButton);
    connLayout->addLayout(connRow);
    m_connDetail = ui::makeWrappedLabel({}, "hint", connCard);
    connLayout->addWidget(m_connDetail);
    root->addWidget(connCard);

    // --- card 3: generator ----------------------------------------------------------------------------
    QFrame* genCard = ui::makeCard(this);
    auto* genLayout = new QVBoxLayout(genCard);
    genLayout->setContentsMargins(20, 16, 20, 16);
    genLayout->setSpacing(10);
    m_genTitle = ui::makeLabel({}, "heading", genCard);
    genLayout->addWidget(m_genTitle);
    m_genHint = ui::makeWrappedLabel({}, "hint", genCard);
    genLayout->addWidget(m_genHint);

    auto* form = new QFormLayout();
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(8);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    m_comment = new QLineEdit(genCard);
    m_comment->setText(m_ctx.settings->get<QString>(keys::kLastKeyComment, defaultComment()));
    m_pass = new QLineEdit(genCard);
    m_pass->setEchoMode(QLineEdit::Password);
    m_pass2 = new QLineEdit(genCard);
    m_pass2->setEchoMode(QLineEdit::Password);
    m_fileValue = new ElidedLabel(genCard);   // a long home directory must not make the page wider
    ui::setRole(m_fileValue, "mono");
    m_commentLabel = new QLabel(genCard);
    m_passLabel = new QLabel(genCard);
    m_pass2Label = new QLabel(genCard);
    m_fileLabel = new QLabel(genCard);
    form->addRow(m_commentLabel, m_comment);
    form->addRow(m_passLabel, m_pass);
    form->addRow(m_pass2Label, m_pass2);
    form->addRow(m_fileLabel, m_fileValue);
    genLayout->addLayout(form);

    m_genError = ui::makeWrappedLabel({}, "error", genCard);
    m_genError->hide();
    genLayout->addWidget(m_genError);
    auto* genButtons = new QHBoxLayout();
    genButtons->addStretch(1);
    m_generate = new QPushButton(genCard);
    ui::setRole(m_generate, "primary");
    genButtons->addWidget(m_generate);
    genLayout->addLayout(genButtons);
    root->addWidget(genCard);
    root->addStretch(1);

    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] { showSelected(); });
    connect(m_refresh, &QPushButton::clicked, this, &KeysTab::reload);
    connect(m_automatic, &QPushButton::clicked, this, [this] {
        m_ctx.ssh->setActiveKeyPath(QString());
        populate();
        showSelected();
        testConnection(false);
    });
    connect(m_useKey, &QPushButton::clicked, this, &KeysTab::useSelected);
    connect(m_addToGitHub, &QPushButton::clicked, this, &KeysTab::addToGitHub);
    connect(m_addToAgent, &QPushButton::clicked, this, &KeysTab::addToAgent);
    connect(m_openGitHubKeys, &QPushButton::clicked, this, [] { ui::openInBrowser(QString(app::kSshKeysUrl)); });
    connect(m_testButton, &QPushButton::clicked, this, [this] { testConnection(true); });
    connect(m_generate, &QPushButton::clicked, this, &KeysTab::generate);
    connect(m_pass, &QLineEdit::textChanged, this, &KeysTab::validateGenerateForm);
    connect(m_pass2, &QLineEdit::textChanged, this, &KeysTab::validateGenerateForm);
    connect(m_comment, &QLineEdit::textChanged, this, &KeysTab::validateGenerateForm);

    m_copyKey->setCopySource([this] { return m_publicKey->toPlainText().trimmed(); });
    retranslateUi();
    validateGenerateForm();
    reload();
}

void KeysTab::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

void KeysTab::retranslateUi()
{
    m_listTitle->setText(tr("SSH keys on this computer"));
    m_listHint->setText(tr("RepoLift talks to GitHub only over SSH keys – no passwords. Keys are detected in %1.")
                            .arg(QDir::toNativeSeparators(SshManager::sshDirectory())));
    m_tree->setHeaderLabels({tr("Active"), tr("Key"), tr("Type"), tr("Fingerprint")});
    m_automatic->setText(tr("Automatic choice"));
    m_automatic->setToolTip(tr("Let ssh pick the key itself (ssh-agent and default keys)"));
    m_refresh->setText(tr("Rescan"));
    m_refresh->setIcon(icons::get(QStringLiteral("view-refresh")));
    m_refresh->setToolTip(tr("Look for keys in the .ssh folder again"));
    m_copyKey->setIdleText(tr("Copy public key"));
    m_copyKey->setToolTip(tr("Copy the public key; paste it at GitHub → Settings → SSH and GPG keys"));
    m_useKey->setText(tr("Use this key"));
    m_useKey->setIcon(icons::get(QStringLiteral("dialog-ok-apply")));
    m_useKey->setToolTip(tr("Use this key for every git operation of RepoLift"));
    m_addToGitHub->setText(tr("Add to GitHub"));
    m_addToGitHub->setIcon(icons::get(QStringLiteral("list-add")));
    m_addToGitHub->setToolTip(tr("Upload the public key to your GitHub account (needs a token with the admin:public_key permission)"));
    m_addToAgent->setText(tr("Add to ssh-agent"));
    m_addToAgent->setToolTip(tr("Unlock the key once with its passphrase and keep it in the ssh-agent"));
    m_openGitHubKeys->setText(tr("Open GitHub key settings"));
    m_openGitHubKeys->setIcon(icons::get(QStringLiteral("internet-web-browser")));

    m_connTitle->setText(tr("Connection to GitHub"));
    m_testButton->setIcon(icons::get(QStringLiteral("network-connect")));
    m_testButton->setToolTip(tr("Runs ssh -T git@github.com"));

    m_genTitle->setText(tr("Generate a new Ed25519 key"));
    m_genHint->setText(tr("Ed25519 is the modern, recommended key type. A passphrase is optional but protects the key if "
                          "someone gets hold of the file."));
    m_commentLabel->setText(tr("Comment"));
    m_comment->setToolTip(tr("A label stored inside the key, usually user@computer"));
    m_passLabel->setText(tr("Passphrase"));
    m_pass->setPlaceholderText(tr("optional"));
    m_pass2Label->setText(tr("Repeat passphrase"));
    m_fileLabel->setText(tr("File"));
    m_fileValue->setText(QDir::toNativeSeparators(SshManager::suggestKeyPath(SshManager::sshDirectory())));
    m_generate->setText(tr("Generate key"));
    m_generate->setIcon(icons::get(QStringLiteral("dialog-password"), icons::Tint::OnAccent));
    m_generate->setToolTip(tr("Create the key pair in the .ssh folder"));

    populate();
    showSelected();
    applyConnection();
}

void KeysTab::setConnection(Connection state, const QString& user)
{
    m_connection = state;
    m_connectionUser = user;
    applyConnection();
}

void KeysTab::applyConnection()
{
    switch (m_connection) {
    case Connection::Untested:
        ui::setBadge(m_connBadge, tr("Not tested"), "neutral");
        m_connDetail->setText(tr("Press \"Test connection\" to check that GitHub accepts your key."));
        break;
    case Connection::Testing:
        ui::setBadge(m_connBadge, tr("Testing…"), "info");
        break;
    case Connection::Connected:
        ui::setBadge(m_connBadge, m_connectionUser.isEmpty() ? tr("Connected") : tr("Connected as %1").arg(m_connectionUser),
                     "success");
        m_connDetail->setText(tr("GitHub accepted your key. Pushing and cloning over SSH will work."));
        break;
    case Connection::Failed:
        ui::setBadge(m_connBadge, tr("Not connected"), "danger");
        m_connDetail->setText(tr("GitHub did not accept any of your keys yet. Add the public key to your "
                                 "GitHub account and test again."));
        break;
    case Connection::NoSsh:
        ui::setBadge(m_connBadge, tr("Not connected"), "danger");
        m_connDetail->setText(tr("The ssh program could not be started. Install it with: sudo pacman -S openssh"));
        break;
    }
    m_testButton->setText(m_testing ? tr("Testing…") : tr("Test connection"));
}

void KeysTab::reload()
{
    m_ctx.ssh->detectKeys(this, [this](QList<SshKeyInfo> keys) {
        m_keys = std::move(keys);
        // Exactly one key and none chosen yet: use it, so git operations are deterministic.
        if (m_keys.size() == 1 && m_ctx.ssh->activeKeyPath().isEmpty()) {
            m_ctx.ssh->setActiveKeyPath(m_keys.first().privatePath);
        }
        if (m_selectedPath.isEmpty() || std::none_of(m_keys.cbegin(), m_keys.cend(), [this](const SshKeyInfo& k) {
                return k.privatePath == m_selectedPath;
            })) {
            m_selectedPath = !m_ctx.ssh->activeKeyPath().isEmpty()
                                 ? m_ctx.ssh->activeKeyPath()
                                 : (m_keys.isEmpty() ? QString() : m_keys.first().privatePath);
        }
        populate();
        showSelected();
        m_fileValue->setText(QDir::toNativeSeparators(SshManager::suggestKeyPath(SshManager::sshDirectory())));
    });
}

void KeysTab::populate()
{
    const QString active = m_ctx.ssh->activeKeyPath();
    m_tree->blockSignals(true);
    m_tree->clear();
    QTreeWidgetItem* toSelect = nullptr;
    for (int i = 0; i < m_keys.size(); ++i) {
        const SshKeyInfo& key = m_keys.at(i);
        auto* item = new QTreeWidgetItem(m_tree);
        item->setText(kColActive, key.privatePath == active ? QStringLiteral("●") : QString());
        item->setTextAlignment(kColActive, Qt::AlignCenter);
        item->setText(kColName, key.fileName() + (key.encrypted ? QStringLiteral("  🔒") : QString()));
        item->setText(kColType, key.type);
        item->setText(kColFingerprint, key.fingerprint);
        item->setToolTip(kColName, key.encrypted ? tr("Protected by a passphrase") : tr("No passphrase"));
        item->setData(0, Qt::UserRole, i);
        if (key.privatePath == m_selectedPath) {
            toSelect = item;
        }
    }
    if (toSelect != nullptr) {
        m_tree->setCurrentItem(toSelect);
    }
    m_tree->blockSignals(false);
}

int KeysTab::selectedIndex() const
{
    const QTreeWidgetItem* item = m_tree->currentItem();
    return item != nullptr ? item->data(0, Qt::UserRole).toInt() : -1;
}

void KeysTab::showSelected()
{
    const int index = selectedIndex();
    const bool has = index >= 0 && index < m_keys.size();
    m_useKey->setEnabled(has);
    m_copyKey->setEnabled(has);
    m_addToGitHub->setEnabled(has);
    m_addToAgent->setEnabled(has && m_keys.at(index).encrypted);

    if (!has) {
        m_details->setText(tr("<b>No SSH key found.</b> Generate one below – it takes a few seconds."));
        m_publicKey->clear();
        return;
    }
    const SshKeyInfo& key = m_keys.at(index);
    m_selectedPath = key.privatePath;
    QStringList lines;
    lines << tr("<b>%1</b> · %2").arg(key.fileName().toHtmlEscaped(), key.type.toHtmlEscaped());
    lines << tr("Fingerprint: %1").arg(key.fingerprint.toHtmlEscaped());
    if (!key.comment.isEmpty()) {
        lines << tr("Comment: %1").arg(key.comment.toHtmlEscaped());
    }
    lines << (key.encrypted ? tr("Protected by a passphrase.") : tr("Not protected by a passphrase."));
    if (!key.hasPublic) {
        lines << tr("The public key file (.pub) is missing.");
    }
    m_details->setText(lines.join(QStringLiteral("<br>")));
    m_publicKey->setPlainText(key.publicKeyText);
    m_copyKey->setEnabled(key.hasPublic);
    m_addToGitHub->setEnabled(key.hasPublic);
}

void KeysTab::useSelected()
{
    const int index = selectedIndex();
    if (index < 0 || index >= m_keys.size()) {
        return;
    }
    m_ctx.ssh->setActiveKeyPath(m_keys.at(index).privatePath);
    populate();
    m_ctx.notifier->status(tr("Active key: %1").arg(m_keys.at(index).fileName()));
    testConnection(false);
}

void KeysTab::addToAgent()
{
    const int index = selectedIndex();
    if (index < 0 || index >= m_keys.size()) {
        return;
    }
    m_ctx.ssh->addToAgent(m_keys.at(index).privatePath, this, [this](bool ok, const QString& error) {
        if (ok) {
            m_ctx.notifier->notify(Severity::Success, tr("Key added to ssh-agent"),
                                   tr("You will not be asked for the passphrase again in this session."));
            testConnection(false);
        } else {
            m_ctx.fixes->report(tr("Adding the key to ssh-agent"), error);
        }
    });
}

void KeysTab::addToGitHub()
{
    const int index = selectedIndex();
    if (index < 0 || index >= m_keys.size() || !m_keys.at(index).hasPublic) {
        return;
    }
    if (!m_ctx.github->hasToken()) {
        Notice notice;
        notice.severity = Severity::Warning;
        notice.title = tr("A GitHub token is needed for this");
        notice.message = tr("Add your token first, or copy the public key and paste it at github.com/settings/keys.");
        notice.actionLabel = tr("Open token settings");
        Notifier* notifier = m_ctx.notifier;
        notice.action = [notifier] { notifier->openSettings(SettingsTab::Token); };
        m_ctx.notifier->post(notice);
        return;
    }
    const QString title = QStringLiteral("RepoLift – %1").arg(QSysInfo::machineHostName());
    m_ctx.github->addSshKey(title, m_keys.at(index).publicKeyText, this, [this](const ApiResult<bool>& result) {
        if (result.ok) {
            m_ctx.notifier->notify(Severity::Success, tr("Key added to GitHub"),
                                   tr("Testing the connection now…"));
            testConnection(false);
        } else {
            m_ctx.fixes->report(tr("Adding the key to GitHub"), result.error.summary());
        }
    });
}

void KeysTab::testConnection(bool explicitRequest)
{
    if (m_testing) {
        return;
    }
    m_testing = true;
    m_testButton->setEnabled(false);
    setConnection(Connection::Testing);

    m_ctx.ssh->testConnection(this, [this, explicitRequest](const SshTestResult& result) {
        m_testing = false;
        m_testButton->setEnabled(true);
        if (result.authenticated) {
            setConnection(Connection::Connected, result.username);
            emit sshStatusChanged(true, result.username);
            return;
        }
        setConnection(result.started ? Connection::Failed : Connection::NoSsh);
        emit sshStatusChanged(false, QString());
        if (explicitRequest) {
            m_ctx.fixes->report(tr("Testing the SSH connection"), result.output);
        }
    });
}

void KeysTab::validateGenerateForm()
{
    const bool mismatch = m_pass->text() != m_pass2->text();
    ui::setInvalid(m_pass2, mismatch && !m_pass2->text().isEmpty());
    const bool commentOk = !m_comment->text().trimmed().isEmpty();
    ui::setInvalid(m_comment, !commentOk);
    if (mismatch && !m_pass2->text().isEmpty()) {
        m_genError->setText(tr("The two passphrases are different."));
        m_genError->show();
    } else {
        m_genError->hide();
    }
    m_generate->setEnabled(!m_generating && commentOk && !mismatch);
}

void KeysTab::generate()
{
    if (m_generating) {
        return;
    }
    const QString path = SshManager::suggestKeyPath(SshManager::sshDirectory());
    const QString comment = m_comment->text().trimmed();
    m_ctx.settings->set(keys::kLastKeyComment, comment);

    SshKeygenParams params;
    params.privatePath = path;
    params.comment = comment;
    params.passphrase = m_pass->text();
    m_generating = true;
    validateGenerateForm();

    m_ctx.ssh->generateKey(params, this, [this, path](bool ok, const QString& error) {
        m_generating = false;
        validateGenerateForm();
        if (!ok) {
            m_ctx.fixes->report(tr("Generating the SSH key"), error);
            return;
        }
        m_pass->clear();
        m_pass2->clear();
        m_selectedPath = path;
        m_ctx.ssh->setActiveKeyPath(path);
        reload();

        Notice notice;
        notice.severity = Severity::Success;
        notice.title = tr("Key created");
        notice.message = tr("Now copy the public key and add it to GitHub (Settings → SSH and GPG keys → New SSH key).");
        notice.actionLabel = tr("Open GitHub key settings");
        notice.action = [] { ui::openInBrowser(QString(app::kSshKeysUrl)); };
        m_ctx.notifier->post(notice);
    });
}

} // namespace rl
