/*
 * RepoLift — main window: owns the services, the four pages, the header bar and the live console.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/ActivityLog.hpp"
#include "core/AppContext.hpp"
#include "core/FixExecutor.hpp"
#include "core/GitHubApi.hpp"
#include "core/GitService.hpp"
#include "core/LanguageManager.hpp"
#include "core/Notifier.hpp"
#include "core/ProcessRunner.hpp"
#include "core/Settings.hpp"
#include "core/SshManager.hpp"
#include "core/ThemeManager.hpp"
#include "core/TokenStore.hpp"

#include <QIcon>
#include <QMainWindow>
#include <QString>

class QAction;
class QButtonGroup;
class QLabel;
class QStackedWidget;
class QToolButton;

namespace rl {

class ConsoleDrawer;
class LocalProjectPage;
class NavigationRail;
class NewProjectPage;
class NoticeBar;
class PageBase;
class RepositoriesPage;
class SettingsPage;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    ~MainWindow() override;

    /// Command line / "Open with": a folder with a .git directory opens in "Local project",
    /// any other folder opens in "New project".
    void openFolder(const QString& folder);

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    enum class SshState { Unknown, Checking, Connected, Refused, Missing };

    void buildHeader();
    void buildBody();
    void buildStatusBar();
    void buildShortcuts();
    void connectServices();
    void restoreWindowState();

    void showPage(Page page);
    [[nodiscard]] PageBase* pageAt(Page page) const;
    [[nodiscard]] PageBase* currentPage() const;

    void startupChecks();
    void onTokenChanged();
    void verifyToken();
    void checkSsh();
    void setSshState(SshState state, const QString& user = {});
    void updateSshBadge();
    void updateAccount();
    void updateIcons();
    void updateLanguageButtons();
    void showAbout();
    void retranslateUi();

    // Services — declared in dependency order (destroyed in reverse order).
    ActivityLog m_log;
    Settings m_settings;
    ProcessRunner m_runner;
    SshManager m_ssh;
    GitService m_git;
    GitHubApi m_github;
    TokenStore m_tokens;
    Notifier m_notifier;
    FixExecutor m_fixes;
    LanguageManager m_language;
    ThemeManager m_theme;
    AppContext m_ctx;

    // Header bar
    QToolButton* m_account = nullptr;
    QLabel* m_sshBadge = nullptr;
    QToolButton* m_sshRetest = nullptr;
    QToolButton* m_langPl = nullptr;
    QToolButton* m_langEn = nullptr;
    QButtonGroup* m_langGroup = nullptr;
    QAction* m_aboutAction = nullptr;

    // Body
    NavigationRail* m_rail = nullptr;
    QWidget* m_noticeHolder = nullptr;
    NoticeBar* m_notices = nullptr;
    QStackedWidget* m_pages = nullptr;
    ConsoleDrawer* m_console = nullptr;
    NewProjectPage* m_newProject = nullptr;
    LocalProjectPage* m_localProject = nullptr;
    RepositoriesPage* m_repositories = nullptr;
    SettingsPage* m_settingsPage = nullptr;
    QLabel* m_versionLabel = nullptr;

    // State
    SshState m_sshState = SshState::Unknown;
    QString m_sshUser;
    bool m_sshToolMissing = false;
    QString m_avatarUrl;
    QIcon m_avatarIcon;
    int m_verifyToken = 0;   ///< bumps on every token change; drops results of an older verification
    bool m_verifying = false;
    bool m_started = false;
    bool m_uiBuilt = false;   ///< LanguageChange can arrive while the constructor is still building the widgets
};

} // namespace rl
