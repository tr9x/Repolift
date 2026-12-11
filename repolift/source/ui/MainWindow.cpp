/*
 * RepoLift — main window implementation.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#include "ui/MainWindow.hpp"

#include "core/AppInfo.hpp"
#include "core/IconProvider.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/dialogs/AboutDialog.hpp"
#include "ui/pages/LocalProjectPage.hpp"
#include "ui/pages/NewProjectPage.hpp"
#include "ui/pages/RepositoriesPage.hpp"
#include "ui/pages/SettingsPage.hpp"
#include "ui/widgets/ConsoleDrawer.hpp"
#include "ui/widgets/NavigationRail.hpp"
#include "ui/widgets/NoticeBar.hpp"

#include <QAction>
#include <QButtonGroup>
#include <QClipboard>
#include <QCloseEvent>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QShortcut>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace rl {

namespace {

constexpr int kAvatarSize = 26;

/// The GitHub avatar is a square picture; the header shows it as a circle.
QPixmap roundedAvatar(const QPixmap& source, int diameter, qreal ratio)
{
    const int pixels = qMax(1, static_cast<int>(diameter * ratio));
    const QPixmap scaled = source.scaled(pixels, pixels, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QPixmap result(pixels, pixels);
    result.fill(Qt::transparent);
    {
        QPainter painter(&result);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath circle;
        circle.addEllipse(QRectF(0, 0, pixels, pixels));
        painter.setClipPath(circle);
        painter.drawPixmap((pixels - scaled.width()) / 2, (pixels - scaled.height()) / 2, scaled);
    }
    result.setDevicePixelRatio(ratio);
    return result;
}

} // namespace

MainWindow::MainWindow()
    : m_runner(&m_log)
    , m_ssh(&m_runner, &m_settings)
    , m_git(&m_runner, &m_ssh)
    , m_github(&m_log)
    , m_fixes(&m_git, &m_ssh, &m_notifier)
    , m_language(&m_settings)
    , m_ctx{&m_settings, &m_log, &m_runner, &m_git, &m_github, &m_tokens, &m_ssh, &m_notifier, &m_fixes, &m_language}
{
    setObjectName(QStringLiteral("MainWindow"));
    setMinimumSize(980, 640);

    // The language and the style sheet must be in place before any widget builds its texts.
    m_language.applySaved();
    m_theme.apply();
    connectServices();   // first: the token handler has to run before the pages react to the same signal

    buildHeader();
    buildBody();
    buildStatusBar();
    buildShortcuts();

    m_uiBuilt = true;
    updateLanguageButtons();
    retranslateUi();
    restoreWindowState();

    QTimer::singleShot(0, this, &MainWindow::startupChecks);
}

MainWindow::~MainWindow()
{
    if (m_notices != nullptr) {
        m_notices->removeEventFilter(this);
    }
    if (m_sshBadge != nullptr) {
        m_sshBadge->removeEventFilter(this);
    }
    m_noticeHolder = nullptr;
    // The pages use the services: destroy them while the services still exist.
    delete takeCentralWidget();
}

// --- construction ----------------------------------------------------------------------------------------------

void MainWindow::buildHeader()
{
    auto* bar = new QToolBar(this);
    bar->setObjectName(QStringLiteral("HeaderBar"));
    bar->setMovable(false);
    bar->setFloatable(false);
    bar->setContextMenuPolicy(Qt::PreventContextMenu);
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->setIconSize(QSize(20, 20));
    addToolBar(Qt::TopToolBarArea, bar);

    // Left: the two sign-in channels — GitHub API (token) and git transport (SSH key).
    m_account = new QToolButton(bar);
    m_account->setObjectName(QStringLiteral("AccountButton"));
    m_account->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_account->setIconSize(QSize(kAvatarSize, kAvatarSize));
    m_account->setCursor(Qt::PointingHandCursor);
    bar->addWidget(m_account);

    m_sshBadge = ui::makeBadge(QString(), "neutral", bar);
    m_sshBadge->setCursor(Qt::PointingHandCursor);
    m_sshBadge->installEventFilter(this);
    bar->addWidget(m_sshBadge);

    m_sshRetest = new QToolButton(bar);
    m_sshRetest->setCursor(Qt::PointingHandCursor);
    bar->addWidget(m_sshRetest);

    // Right: language switch and "About".
    auto* spacer = new QWidget(bar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(spacer);

    m_langPl = new QToolButton(bar);
    m_langPl->setObjectName(QStringLiteral("LangButton"));
    m_langPl->setText(QStringLiteral("PL"));
    m_langPl->setCheckable(true);
    m_langPl->setCursor(Qt::PointingHandCursor);
    m_langEn = new QToolButton(bar);
    m_langEn->setObjectName(QStringLiteral("LangButton"));
    m_langEn->setText(QStringLiteral("EN"));
    m_langEn->setCheckable(true);
    m_langEn->setCursor(Qt::PointingHandCursor);
    m_langGroup = new QButtonGroup(this);
    m_langGroup->setExclusive(true);
    m_langGroup->addButton(m_langPl, static_cast<int>(Language::Polish));
    m_langGroup->addButton(m_langEn, static_cast<int>(Language::English));
    bar->addWidget(m_langPl);
    bar->addWidget(m_langEn);

    m_aboutAction = bar->addAction(QString());
    m_aboutAction->setShortcut(QKeySequence::HelpContents);

    updateIcons();

    connect(m_account, &QToolButton::clicked, this, [this] { m_notifier.openSettings(SettingsTab::Token); });
    connect(m_sshRetest, &QToolButton::clicked, this, &MainWindow::checkSsh);
    connect(m_langGroup, &QButtonGroup::idClicked, this,
            [this](int id) { m_language.apply(static_cast<Language>(id)); });
    connect(m_aboutAction, &QAction::triggered, this, &MainWindow::showAbout);
}

void MainWindow::buildBody()
{
    auto* central = new QWidget(this);
    auto* outer = new QVBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto* row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);

    m_rail = new NavigationRail(central);
    row->addWidget(m_rail);

    auto* column = new QVBoxLayout();
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);

    // The notice bar needs an outer margin; the holder disappears together with the bar (see eventFilter()).
    m_noticeHolder = new QWidget(central);
    auto* holderLayout = new QVBoxLayout(m_noticeHolder);
    holderLayout->setContentsMargins(22, 12, 22, 0);
    m_notices = new NoticeBar(m_noticeHolder);
    holderLayout->addWidget(m_notices);
    m_noticeHolder->hide();
    m_notices->installEventFilter(this);
    column->addWidget(m_noticeHolder);

    // The order of the pages is the order of the Page enum.
    m_pages = new QStackedWidget(central);
    m_newProject = new NewProjectPage(m_ctx, m_pages);
    m_localProject = new LocalProjectPage(m_ctx, m_pages);
    m_repositories = new RepositoriesPage(m_ctx, m_pages);
    m_settingsPage = new SettingsPage(m_ctx, m_pages);
    m_pages->addWidget(m_newProject);
    m_pages->addWidget(m_localProject);
    m_pages->addWidget(m_repositories);
    m_pages->addWidget(m_settingsPage);
    column->addWidget(m_pages, 1);

    row->addLayout(column, 1);
    outer->addLayout(row, 1);

    m_console = new ConsoleDrawer(&m_log, &m_settings, central);
    outer->addWidget(m_console);
    setCentralWidget(central);

    connect(m_rail, &NavigationRail::pageRequested, this, &MainWindow::showPage);
    connect(m_settingsPage, &SettingsPage::sshStatusChanged, this, [this](bool authenticated, const QString& user) {
        if (authenticated) {
            setSshState(SshState::Connected, user);
        } else {
            setSshState(m_sshToolMissing ? SshState::Missing : SshState::Refused);
        }
    });

    // Messages from the pages and services.
    connect(&m_notifier, &Notifier::noticePosted, this, [this](const Notice& notice) { m_notices->showNotice(notice); });
    connect(&m_notifier, &Notifier::noticeCleared, m_notices, &NoticeBar::dismiss);
    connect(&m_notifier, &Notifier::statusMessage, this,
            [this](const QString& text, int timeoutMs) { statusBar()->showMessage(text, timeoutMs); });
    connect(&m_notifier, &Notifier::navigateRequested, this, &MainWindow::showPage);
    connect(&m_notifier, &Notifier::settingsRequested, this, [this](SettingsTab tab) {
        showPage(Page::Settings);
        m_settingsPage->selectTab(tab);
    });
    connect(&m_notifier, &Notifier::localProjectRequested, this, [this](const QString& folder) {
        showPage(Page::LocalProject);   // first: its first activation restores the last project ...
        m_localProject->openProject(folder);   // ... which the requested folder then replaces
    });
    connect(&m_notifier, &Notifier::newProjectRequested, this, [this](const QString& folder) {
        showPage(Page::NewProject);
        m_newProject->setFolder(folder);
    });
    connect(&m_notifier, &Notifier::consoleRequested, this, [this](bool expand) { m_console->setExpanded(expand); });
}

void MainWindow::buildStatusBar()
{
    QStatusBar* bar = statusBar();
    bar->setSizeGripEnabled(false);
    m_versionLabel = new QLabel(bar);
    m_versionLabel->setProperty("role", QStringLiteral("hint"));
    bar->addPermanentWidget(m_versionLabel);
}

void MainWindow::buildShortcuts()
{
    const struct {
        Qt::Key key;
        Page page;
    } pageKeys[] = {
        {Qt::Key_1, Page::NewProject},
        {Qt::Key_2, Page::LocalProject},
        {Qt::Key_3, Page::Repositories},
        {Qt::Key_4, Page::Settings},
    };
    for (const auto& entry : pageKeys) {
        auto* shortcut = new QShortcut(QKeySequence(Qt::CTRL | entry.key), this);
        connect(shortcut, &QShortcut::activated, this, [this, page = entry.page] { showPage(page); });
    }

    auto* console = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_L), this);
    connect(console, &QShortcut::activated, this, [this] { m_console->setExpanded(!m_console->isExpanded()); });

    auto* refresh = new QShortcut(QKeySequence::Refresh, this);
    connect(refresh, &QShortcut::activated, this, [this] {
        if (PageBase* page = currentPage()) {
            page->refresh();
        }
    });

    auto* quit = new QShortcut(QKeySequence::Quit, this);
    connect(quit, &QShortcut::activated, this, &QWidget::close);
}

void MainWindow::connectServices()
{
    connect(&m_tokens, &TokenStore::tokenChanged, this, &MainWindow::onTokenChanged);
    connect(&m_tokens, &TokenStore::operationFinished, this,
            [this](TokenStore::Operation operation, bool ok, const QString& error) {
                if (operation == TokenStore::Operation::Load && !ok) {
                    Notice notice;
                    notice.severity = Severity::Warning;
                    notice.retranslate = [error](Notice& n) {
                        n.title = tr("KDE Wallet could not be read");
                        n.message = tr("The stored token could not be loaded (%1). Paste the token again in "
                                       "\"Keys and Settings\".")
                                        .arg(error);
                    };
                    notice.retranslate(notice);
                    m_notifier.post(notice);
                }
            });
    connect(&m_github, &GitHubApi::profileChanged, this, &MainWindow::updateAccount);
    connect(&m_language, &LanguageManager::languageChanged, this, &MainWindow::updateLanguageButtons);
    connect(&m_log, &ActivityLog::taskFinished, this, [this](const QString& title, bool ok) {
        statusBar()->showMessage(ok ? tr("Finished: %1").arg(title) : tr("Failed: %1").arg(title), 8000);
    });
}

void MainWindow::restoreWindowState()
{
    resize(1180, 780);
    const QByteArray geometry = m_settings.get<QByteArray>(keys::kWindowGeometry);
    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
    }
    const int saved = m_settings.get<int>(keys::kLastPage, 0);
    showPage(saved >= 0 && saved <= static_cast<int>(Page::Settings) ? static_cast<Page>(saved) : Page::NewProject);
}

// --- pages ------------------------------------------------------------------------------------------------------

PageBase* MainWindow::pageAt(Page page) const
{
    switch (page) {
    case Page::NewProject:
        return m_newProject;
    case Page::LocalProject:
        return m_localProject;
    case Page::Repositories:
        return m_repositories;
    case Page::Settings:
        return m_settingsPage;
    }
    return m_newProject;
}

PageBase* MainWindow::currentPage() const
{
    return qobject_cast<PageBase*>(m_pages->currentWidget());
}

void MainWindow::showPage(Page page)
{
    PageBase* target = pageAt(page);
    if (m_pages->currentWidget() != target) {
        m_pages->setCurrentWidget(target);
    }
    m_rail->setCurrent(page);
    m_settings.set(keys::kLastPage, static_cast<int>(page));
    target->onActivated();
}

void MainWindow::openFolder(const QString& folder)
{
    const QFileInfo info(folder);
    if (!info.isDir()) {
        m_notifier.notify(Severity::Warning, tr("This is not a folder"), QDir::toNativeSeparators(folder));
        return;
    }
    const QString path = QDir::cleanPath(info.absoluteFilePath());
    if (QFileInfo::exists(path + QStringLiteral("/.git"))) {
        m_notifier.openLocalProject(path);
    } else {
        m_notifier.openNewProject(path);
    }
}

// --- start-up, token and SSH state ----------------------------------------------------------------------------

void MainWindow::startupChecks()
{
    if (m_started) {
        return;
    }
    m_started = true;

    QStringList missing;
    for (const QString& program : {QStringLiteral("git"), QStringLiteral("ssh"), QStringLiteral("ssh-keygen")}) {
        if (QStandardPaths::findExecutable(program).isEmpty()) {
            missing << program;
        }
    }
    if (!missing.isEmpty()) {
        const QString command = QStringLiteral("sudo pacman -S git openssh");
        Notice notice;
        notice.severity = Severity::Error;
        notice.retranslate = [missingList = missing.join(QStringLiteral(", ")), command](Notice& n) {
            n.title = tr("Some required programs are missing");
            n.message = tr("RepoLift needs: %1. On Arch Linux install them with: %2").arg(missingList, command);
            n.actionLabel = tr("Copy command");
        };
        notice.retranslate(notice);
        notice.action = [this, command] {
            QGuiApplication::clipboard()->setText(command);
            m_notifier.status(tr("The command was copied to the clipboard."));
        };
        m_notifier.post(notice);
        m_log.warning(QStringLiteral("Missing programs: %1").arg(missing.join(QStringLiteral(", "))));
    }

    m_tokens.load();   // answers with tokenChanged(); the handler verifies the token
    checkSsh();
}

void MainWindow::onTokenChanged()
{
    const QString token = m_tokens.token();
    ++m_verifyToken;   // a verification that is still running belongs to the previous token
    m_verifying = false;

    if (!token.isEmpty() && token == m_github.token() && m_github.profile().isValid()) {
        updateAccount();   // the token tab has just verified and saved this very token
        return;
    }
    m_github.setToken(token);
    m_github.clearProfile();
    if (token.isEmpty()) {
        updateAccount();
        return;
    }
    verifyToken();
}

void MainWindow::verifyToken()
{
    const int generation = m_verifyToken;
    m_verifying = true;
    updateAccount();
    m_github.verifyToken(this, [this, generation](const ApiResult<UserProfile>& result) {
        if (generation != m_verifyToken) {
            return;
        }
        m_verifying = false;
        if (!result.ok) {
            if (result.error.httpStatus == 0) {
                // No network (or GitHub is down): not worth a red notice at every start.
                m_log.warning(QStringLiteral("Could not verify the token: %1").arg(result.error.summary()));
                m_notifier.status(tr("GitHub is not reachable – your account could not be verified."), 10000);
            } else {
                m_fixes.report(tr("Verifying the GitHub token"), result.error.summary());
            }
        }
        updateAccount();
    });
}

void MainWindow::checkSsh()
{
    m_sshToolMissing = QStandardPaths::findExecutable(QStringLiteral("ssh")).isEmpty();
    if (m_sshToolMissing) {
        setSshState(SshState::Missing);
        return;
    }
    setSshState(SshState::Checking);
    m_settingsPage->testSshConnection();   // answers with sshStatusChanged()
}

void MainWindow::setSshState(SshState state, const QString& user)
{
    m_sshState = state;
    m_sshUser = user;
    updateSshBadge();
}

void MainWindow::updateSshBadge()
{
    if (m_sshBadge == nullptr) {
        return;
    }
    QString text;
    QString tip;
    const char* kind = "neutral";
    switch (m_sshState) {
    case SshState::Unknown:
        text = tr("SSH: not checked");
        tip = tr("Click to open the SSH key settings.");
        break;
    case SshState::Checking:
        text = tr("SSH: checking…");
        tip = tr("Testing the connection to github.com with your SSH key…");
        break;
    case SshState::Connected:
        text = m_sshUser.isEmpty() ? tr("SSH: connected") : tr("SSH: connected as %1").arg(m_sshUser);
        tip = tr("GitHub accepts your SSH key, so git can push and pull without a password. Click to open the key "
                 "settings.");
        kind = "success";
        break;
    case SshState::Refused:
        text = tr("SSH: no access");
        tip = tr("GitHub did not accept any of your SSH keys. Click to create a key or add it to GitHub.");
        kind = "warning";
        break;
    case SshState::Missing:
        text = tr("SSH: not installed");
        tip = tr("The \"ssh\" program was not found. Install it with: sudo pacman -S openssh");
        kind = "danger";
        break;
    }
    ui::setBadge(m_sshBadge, text, kind);
    m_sshBadge->setToolTip(tip);
    m_sshRetest->setEnabled(m_sshState != SshState::Checking);
}

void MainWindow::updateAccount()
{
    if (m_account == nullptr) {
        return;
    }
    const UserProfile& profile = m_github.profile();
    if (profile.isValid()) {
        m_account->setText(profile.login);
        m_account->setToolTip(profile.name.isEmpty()
                                  ? tr("Signed in to GitHub as %1. Click to manage the token.").arg(profile.login)
                                  : tr("Signed in to GitHub as %1 (%2). Click to manage the token.")
                                        .arg(profile.name, profile.login));
        if (profile.avatarUrl != m_avatarUrl) {
            m_avatarUrl = profile.avatarUrl;
            m_avatarIcon = QIcon();
            if (!m_avatarUrl.isEmpty()) {
                const QString url = m_avatarUrl;
                m_github.fetchAvatar(url, this, [this, url](const QPixmap& pixmap) {
                    if (url != m_avatarUrl || pixmap.isNull()) {
                        return;
                    }
                    m_avatarIcon = QIcon(roundedAvatar(pixmap, kAvatarSize, devicePixelRatioF()));
                    updateAccount();
                });
            }
        }
        m_account->setIcon(m_avatarIcon.isNull() ? icons::get(QStringLiteral("user-identity")) : m_avatarIcon);
        return;
    }

    m_avatarUrl.clear();
    m_avatarIcon = QIcon();
    m_account->setIcon(icons::get(QStringLiteral("user-identity")));
    if (m_tokens.hasToken()) {
        m_account->setText(m_verifying ? tr("Checking token…") : tr("Token not verified"));
        m_account->setToolTip(m_verifying ? tr("Asking GitHub who owns the stored token…")
                                          : tr("The stored token could not be verified. Click to open the token settings."));
    } else {
        m_account->setText(tr("Sign in to GitHub"));
        m_account->setToolTip(tr("No GitHub token yet. Click to add one – it is needed to create repositories and "
                                 "publish releases."));
    }
}

void MainWindow::updateIcons()
{
    if (m_sshRetest != nullptr) {
        m_sshRetest->setIcon(icons::get(QStringLiteral("view-refresh")));
    }
    if (m_aboutAction != nullptr) {
        m_aboutAction->setIcon(icons::get(QStringLiteral("help-about")));
    }
    updateAccount();
}

void MainWindow::updateLanguageButtons()
{
    if (m_langPl == nullptr) {
        return;
    }
    const bool polish = m_language.current() == Language::Polish;
    m_langPl->setChecked(polish);
    m_langEn->setChecked(!polish);
}

void MainWindow::showAbout()
{
    auto* dialog = new AboutDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->open();
}

// --- events -----------------------------------------------------------------------------------------------------

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_notices && m_noticeHolder != nullptr) {
        if (event->type() == QEvent::ShowToParent) {
            m_noticeHolder->show();
        } else if (event->type() == QEvent::HideToParent) {
            m_noticeHolder->hide();
        }
    } else if (watched == m_sshBadge && event->type() == QEvent::MouseButtonRelease) {
        m_notifier.openSettings(SettingsTab::Keys);
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::changeEvent(QEvent* event)
{
    if (m_uiBuilt) {
        if (event->type() == QEvent::LanguageChange) {
            retranslateUi();
        } else if (event->type() == QEvent::PaletteChange) {
            updateIcons();   // the embedded fallback icons are tinted with the palette
        }
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (m_log.isBusy()) {
        QMessageBox box(QMessageBox::Warning, tr("An operation is still running"),
                        tr("\"%1\" has not finished yet. If you close RepoLift now, the operation is interrupted and "
                           "a project may stay half uploaded.")
                            .arg(m_log.currentTitle()),
                        QMessageBox::NoButton, this);
        QPushButton* quit = box.addButton(tr("Close anyway"), QMessageBox::DestructiveRole);
        QPushButton* stay = box.addButton(tr("Keep working"), QMessageBox::RejectRole);
        box.setDefaultButton(stay);
        box.exec();
        if (box.clickedButton() != quit) {
            event->ignore();
            return;
        }
        m_runner.cancelAll();
    }
    m_settings.set(keys::kWindowGeometry, saveGeometry());
    m_settings.sync();
    event->accept();
}

void MainWindow::retranslateUi()
{
    if (!m_uiBuilt) {
        return;
    }
    setWindowTitle(QStringLiteral("%1 v%2").arg(QString(app::kDisplayName), app::version()));
    m_versionLabel->setText(tr("%1 v%2 · Qt %3").arg(QString(app::kDisplayName), app::version(), QString::fromLatin1(qVersion())));
    m_sshRetest->setToolTip(tr("Test the SSH connection to GitHub again"));
    m_langPl->setToolTip(tr("Interface language: %1").arg(QStringLiteral("Polski")));
    m_langEn->setToolTip(tr("Interface language: %1").arg(QStringLiteral("English")));
    m_aboutAction->setText(tr("About"));
    m_aboutAction->setToolTip(tr("About RepoLift and how to support the author (F1)"));
    updateSshBadge();
    updateAccount();
}

} // namespace rl
