/*
 * RepoLift — "Local project" page (Sync & Commit): changes, diff, commit, push and pull.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 */
#pragma once

#include "core/GitHubApi.hpp"
#include "core/GitTypes.hpp"
#include "ui/pages/PageBase.hpp"

#include <QElapsedTimer>
#include <QHash>
#include <QStandardItemModel>

#include <memory>
#include <optional>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QModelIndex;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTreeView;
class QTreeWidget;

namespace rl {

class DiffView;
class ElidedLabel;
class Workflow;
struct FileReport;
struct FixContext;

class LocalProjectPage : public PageBase {
    Q_OBJECT
public:
    explicit LocalProjectPage(const AppContext& context, QWidget* parent = nullptr);

    /// Opens a project folder (any folder inside a repository works; the repository root is used).
    void openProject(const QString& folder);
    void onActivated() override;
    void refresh() override;

protected:
    void retranslateUi() override;
    void changeEvent(QEvent* event) override;
    bool event(QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    struct CommitJob {
        bool push = false;
        QString message;
        QStringList paths;           ///< new paths of the checked changes (index of the commit)
        QStringList ignoreRules;     ///< exclusions chosen in the pre-flight dialog (untracked files)
        QStringList lfsPaths;
        QString branch;
        bool commitCreated = false;
        bool cancelled = false;
    };
    using JobPtr = std::shared_ptr<CommitJob>;

    enum class EmptyKind { NoProject, NotRepository, Failed };
    enum Column { ColumnFile = 0, ColumnStatus = 1 };
    enum Role { PathRole = Qt::UserRole + 1, KindRole };

    void buildUi();
    QWidget* buildEmptyPage();
    QWidget* buildMainPage();
    void showEmptyState(EmptyKind kind, const QString& folder);
    void updateEmptyTexts();
    void chooseFolder();
    void loadRecent();
    void resolveRepository(const QString& folder);
    void adoptRoot(const QString& root);
    void reload();
    void applyStatus(const RepoStatus& status);
    void populateChanges();
    void applyChangeColors();
    void updateSelectionSummary();
    void setAllChecked(bool checked);
    void showDiffFor(const QString& path);
    void populateHistory(const QList<CommitInfo>& commits);
    void updateSyncBadge();
    void updateRemote(const QString& url);
    void updateControls();
    void setBusy(bool busy);
    void createBranchInteractive();
    void switchToBranch(const QString& name);
    void pullChanges();
    void openOnGitHub();
    [[nodiscard]] QStringList checkedPaths() const;
    [[nodiscard]] QStringList renameOriginals(const QStringList& newPaths) const;
    [[nodiscard]] const FileChange* changeFor(const QString& path) const;
    [[nodiscard]] FixContext fixContext();
    [[nodiscard]] QString kindLabel(ChangeKind kind) const;
    [[nodiscard]] QColor kindColor(ChangeKind kind) const;
    [[nodiscard]] bool canSendWithoutCommit() const;

    // commit / push workflow
    void startCommit(bool push);
    void stepIdentity(Workflow* wf, const JobPtr& job);
    void stepRemote(Workflow* wf, const JobPtr& job);
    void stepFiles(Workflow* wf, const JobPtr& job);
    void askPreflight(Workflow* wf, const JobPtr& job, const FileReport& report);
    void stepIgnore(Workflow* wf, const JobPtr& job);
    void stepLfs(Workflow* wf, const JobPtr& job);
    void stepStage(Workflow* wf, const JobPtr& job);
    void stepCommit(Workflow* wf, const JobPtr& job);
    void stepPush(Workflow* wf, const JobPtr& job);
    void failStep(Workflow* wf, const QString& operation, const QString& output);
    void onCommitFinished(bool ok, const JobPtr& job);

    QStackedWidget* m_stack = nullptr;

    // empty state
    QLabel* m_emptyIcon = nullptr;
    QLabel* m_emptyTitle = nullptr;
    QLabel* m_emptyText = nullptr;
    QPushButton* m_emptyChoose = nullptr;
    QPushButton* m_emptyCreate = nullptr;
    EmptyKind m_emptyKind = EmptyKind::NoProject;
    QString m_emptyFolder;

    // header
    QLabel* m_title = nullptr;
    QLabel* m_subtitle = nullptr;
    QLabel* m_folderLabel = nullptr;
    QComboBox* m_folderCombo = nullptr;
    QPushButton* m_browse = nullptr;
    QPushButton* m_reload = nullptr;
    QLabel* m_branchLabel = nullptr;
    QComboBox* m_branchCombo = nullptr;
    QPushButton* m_newBranch = nullptr;
    QLabel* m_syncBadge = nullptr;
    QLabel* m_remoteCaption = nullptr;
    ElidedLabel* m_remoteLabel = nullptr;
    QPushButton* m_pull = nullptr;
    QPushButton* m_openWeb = nullptr;

    // HTTPS remote warning
    QFrame* m_httpsWarning = nullptr;
    QLabel* m_httpsIcon = nullptr;
    QLabel* m_httpsTitle = nullptr;
    QLabel* m_httpsText = nullptr;
    QPushButton* m_httpsFix = nullptr;

    // changes + commit
    QSplitter* m_split = nullptr;
    QSplitter* m_rightSplit = nullptr;
    QLabel* m_changesHeading = nullptr;
    QCheckBox* m_selectAll = nullptr;
    QLabel* m_selectionLabel = nullptr;
    QStackedWidget* m_changesStack = nullptr;
    QTreeView* m_changesView = nullptr;
    QLabel* m_noChanges = nullptr;
    QStandardItemModel m_changesModel;
    QLabel* m_messageLabel = nullptr;
    QPlainTextEdit* m_message = nullptr;
    QPushButton* m_commitPush = nullptr;
    QPushButton* m_commitOnly = nullptr;
    QLabel* m_commitHint = nullptr;

    // diff + history
    QLabel* m_diffHeading = nullptr;
    ElidedLabel* m_diffFile = nullptr;
    DiffView* m_diff = nullptr;
    QLabel* m_historyHeading = nullptr;
    QTreeWidget* m_history = nullptr;

    // state
    QString m_root;
    RepoStatus m_status;
    QString m_remoteUrl;
    std::optional<RepoRef> m_repoRef;
    QHash<QString, bool> m_checked;   ///< user's choice per path (survives refreshes)
    QString m_selectedPath;
    int m_reloadToken = 0;
    int m_diffToken = 0;
    bool m_busy = false;
    bool m_bulk = false;
    bool m_loading = false;
    bool m_restored = false;
    QElapsedTimer m_lastReload;
};

} // namespace rl
